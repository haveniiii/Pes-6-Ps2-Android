package org.ps2recomp.pes6;

import android.app.Activity;
import android.app.ActivityManager;
import android.app.AlertDialog;
import android.app.ApplicationExitInfo;
import android.content.BroadcastReceiver;
import android.content.Context;
import android.content.Intent;
import android.content.IntentFilter;
import android.content.SharedPreferences;
import android.net.ConnectivityManager;
import android.net.Network;
import android.net.NetworkCapabilities;
import android.os.BatteryManager;
import android.os.Build;
import android.os.Handler;
import android.os.HandlerThread;
import android.os.PowerManager;
import android.os.Process;
import android.os.SystemClock;
import android.util.Log;
import android.widget.Toast;

import java.io.BufferedReader;
import java.io.ByteArrayInputStream;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.FileReader;
import java.io.FileWriter;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.io.RandomAccessFile;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.security.GeneralSecurityException;
import java.security.KeyStore;
import java.security.SecureRandom;
import java.security.cert.CertificateFactory;
import java.util.regex.Matcher;

import javax.net.ssl.HttpsURLConnection;
import javax.net.ssl.SSLContext;
import javax.net.ssl.TrustManagerFactory;

/**
 * Registros de errores, rendimiento y red (docs/registros.md). Sin un sí no mide, no guarda y no envía nada.
 *
 * El juego ya escribe pes6.log (y partido.log en el partido online). Aquí se agrega un .tel con muestras del teléfono, se
 * resume todo (Resumen) y se manda a server/registros.py: al salir de un partido, y al abrir la app lo que quedó de la vez
 * anterior, también si se cerró de golpe. Nunca envía durante un partido.
 */
final class Registros {

    private static final String TAG = "Pes6Registros", PREFS = "registros";
    private static final long CADA_MS = 30_000, PRIMERA_MS = 4_000;
    private static final int MAX_COLA = 20;

    private static Handler worker;  // un solo hilo, de baja prioridad
    // Solo del hilo worker:
    private static long opened, offset;
    private static boolean running, ended, away;
    private static File tel;  // el de esta sesión
    private static volatile boolean inMatch;
    private static String base, session;
    private static Tick tick;
    private static Intent battery;  // el último aviso; solo en el hilo de registros

    private Registros() {}

    // ---------------------------------------------------------------- permiso

    private static SharedPreferences prefs(Context c) { return c.getSharedPreferences(PREFS, Context.MODE_PRIVATE); }

    static boolean permitido(Context c) { return prefs(c).getBoolean("permiso", false); }

    /** Una APK compilada sin el certificado del servidor no pregunta ni registra. */
    static boolean disponible(Context c) {
        try (InputStream in = c.getAssets().open("registros.crt")) { return true; } catch (IOException e) { return false; }
    }

    /** La primera vez pregunta; después sigue directo. */
    static void preguntar(Activity a, Runnable then) {
        if (prefs(a).contains("permiso") || !disponible(a)) { then.run(); return; }
        new AlertDialog.Builder(a)
                .setTitle(Idioma.t("¿Enviar registros para mejorar el juego?", "Send logs to improve the game?"))
                .setMessage(Idioma.t("Se envían errores, fps, resolución elegida, temperatura, batería, calidad de la conexión, si sales de la app en un partido y el modelo y chip gráfico del teléfono, con un "
                        + "número al azar.\n\nNunca se envían tu nombre, tu IP, tu ubicación, tus partidas ni lo que pulsas. Se borran "
                        + "a los 30 días.\n\nPuedes cambiarlo o borrarlos en la rueda de ajustes, REGISTROS.",
                        "They include errors, fps, chosen resolution, temperature, battery, connection quality, whether you leave the app during a match and the phone model and graphics chip, with a random "
                        + "number.\n\nYour name, IP, location, saved games and button presses are never sent. Logs are deleted after "
                        + "30 days.\n\nYou can change this or delete them from the settings wheel, LOGS."))
                .setCancelable(false)
                .setPositiveButton(Idioma.t("Sí, enviar", "Yes, send"), (d, w) -> { prefs(a).edit().putBoolean("permiso", true).commit(); then.run(); })
                .setNegativeButton("No", (d, w) -> { prefs(a).edit().putBoolean("permiso", false).commit(); then.run(); })
                .show();
    }

    /** El botón REGISTROS de la rueda de ajustes. */
    static void ajustes(Activity a) {
        if (!disponible(a)) { Toast.makeText(a, Idioma.t("Esta versión no envía registros.", "This version does not send logs."), Toast.LENGTH_LONG).show(); return; }
        boolean on = permitido(a);
        new AlertDialog.Builder(a)
                .setTitle(on ? Idioma.t("Registros: se envían", "Logs: on") : Idioma.t("Registros: apagados", "Logs: off"))
                .setMessage(Idioma.t("Errores, rendimiento y red, sin datos personales.", "Errors, performance and network, no personal data."))
                .setPositiveButton(on ? Idioma.t("Dejar de enviar", "Stop sending") : Idioma.t("Enviar", "Send"), (d, w) -> {
                    prefs(a).edit().putBoolean("permiso", !on).commit();
                    if (on) enWorker(() -> vaciar(cola(a)));
                    Toast.makeText(a, on ? Idioma.t("Ya no se envían registros.", "Logs are no longer sent.")
                            : Idioma.t("Se enviarán desde la próxima vez que abras el juego.", "They will be sent from the next time you open the game."), Toast.LENGTH_LONG).show();
                })
                .setNeutralButton(Idioma.t("Borrar lo enviado", "Delete what was sent"), (d, w) -> enWorker(() -> {
                    boolean ok = borrar(a);
                    a.runOnUiThread(() -> Toast.makeText(a, ok ? Idioma.t("Se borraron los registros y comentarios de este teléfono.", "This phone's logs and comments were deleted.")
                            : Idioma.t("No se pudo borrar: revisa la conexión y prueba de nuevo.", "Could not delete: check your connection and try again."), Toast.LENGTH_LONG).show());
                }))
                .setNegativeButton(Idioma.t("Volver", "Back"), null)
                .show();
    }

    // ---------------------------------------------------------------- ciclo de la app

    /** Antes de que el nativo abra (y vacíe) name.log: aparta el de la vez anterior. */
    static void abrir(Context context, String name) {
        Context c = context.getApplicationContext();
        if (!permitido(c) || !disponible(c)) return;
        File dir = c.getExternalFilesDir(null);
        if (dir == null) return;
        for (String ext : new String[] {".log", ".tel"}) {
            File old = new File(dir, name + ".ant" + ext);
            old.delete();
            new File(dir, name + ext).renameTo(old);
        }
        String id = azar(8);
        try (FileWriter w = new FileWriter(new File(dir, name + ".tel"))) {
            w.write("sesion " + id + " " + Process.myPid() + " " + version(c) + "\n");
        } catch (IOException e) {
            Log.w(TAG, "abrir: " + e);
            return;
        }
        long now = SystemClock.elapsedRealtime();
        enWorker(() -> {
            base = name;
            session = id;
            opened = now;
            offset = 0;
            inMatch = ended = away = false;
            tel = new File(dir, name + ".tel");
            if (name.equals("partido")) vigilarRed(c);
            if (!name.equals("pes6")) return;  // el proceso del partido solo mide: envía el del juego, al volver
            cerrar(c, "pes6.ant");
            cerrar(c, "partido.ant");
            if (!partidoAbierto(c)) cerrar(c, "partido");
            enviar(c);
        });
    }

    static void seguir(Context context) {
        Context c = context.getApplicationContext();
        enWorker(() -> {
            if (base == null || running) return;
            running = true;
            if (away) evento("frente");
            away = false;
            worker.postDelayed(tick = new Tick(c), PRIMERA_MS);
        });
    }

    static void pausar(Context c) {
        boolean on = ((PowerManager) c.getSystemService(Context.POWER_SERVICE)).isInteractive();
        enWorker(() -> {
            if (running) evento(on ? "fondo" : "apagada");
            away = running;
            running = false;
        });
    }

    /** Del partido online: cuándo terminó. */
    static void terminado() { enWorker(() -> evento("fin")); }

    /** Lo que puede cortar un partido, con su segundo, en el .tel. En el hilo de registros. */
    private static void evento(String what) {
        if (tel == null) return;
        try (FileWriter w = new FileWriter(tel, true)) {
            w.write((SystemClock.elapsedRealtime() - opened) / 1000 + " " + what + "\n");
        } catch (IOException e) { Log.w(TAG, "evento: " + e); }
    }

    private static void vigilarRed(Context c) {
        ((ConnectivityManager) c.getSystemService(Context.CONNECTIVITY_SERVICE)).registerDefaultNetworkCallback(new ConnectivityManager.NetworkCallback() {
            private Network last;
            private boolean lost;
            @Override public void onAvailable(Network n) {
                if (lost) evento("con-red");
                else if (last != null && !n.equals(last)) evento("cambio-red");
                last = n;
                lost = false;
            }
            @Override public void onLost(Network n) { lost = true; evento("sin-red"); }
        }, worker);
    }

    private static final class Tick implements Runnable {
        private final Context c;
        private final String mine = session;

        Tick(Context c) { this.c = c; }

        @Override
        public void run() {
            if (!running || tick != this || !mine.equals(session) || !permitido(c)) return;
            File dir = c.getExternalFilesDir(null);
            if (dir != null) {
                muestra(c, new File(dir, base + ".tel"));
                if (base.equals("pes6")) {
                    boolean was = ended;
                    escena(new File(dir, "pes6.log"));
                    if (was && !inMatch) {  // dos lecturas seguidas fuera del partido: terminó
                        ended = false;
                        guardar(c, "pes6", session, -1, version(c));
                    }
                    if (!inMatch) {
                        if (!partidoAbierto(c)) cerrar(c, "partido");
                        enviar(c);
                    }
                }
            }
            worker.postDelayed(this, CADA_MS);
        }
    }

    private static synchronized void enWorker(Runnable r) {
        if (worker == null) {
            HandlerThread t = new HandlerThread("registros", Process.THREAD_PRIORITY_BACKGROUND);
            t.start();
            worker = new Handler(t.getLooper());
        }
        worker.post(() -> {
            try { r.run(); } catch (RuntimeException e) { Log.w(TAG, "registros", e); }  // esto nunca puede botar el juego
        });
    }

    // ---------------------------------------------------------------- mediciones

    private static void muestra(Context c, File tel) {
        if (battery == null) {  // escucha los cambios: pedir solo el último aviso puede devolver uno viejo
            Intent first = c.registerReceiver(new BroadcastReceiver() {
                @Override public void onReceive(Context x, Intent i) { battery = i; }
            }, new IntentFilter(Intent.ACTION_BATTERY_CHANGED), null, worker);
            if (first == null) return;
            battery = first;
        }
        Intent b = battery;
        BatteryManager gauge = (BatteryManager) c.getSystemService(Context.BATTERY_SERVICE);
        int scale = Math.max(1, b.getIntExtra(BatteryManager.EXTRA_SCALE, 100));
        PowerManager power = (PowerManager) c.getSystemService(Context.POWER_SERVICE);
        String line = Resumen.muestra((SystemClock.elapsedRealtime() - opened) / 1000, b.getIntExtra(BatteryManager.EXTRA_TEMPERATURE, 0) / 10f,
                b.getIntExtra(BatteryManager.EXTRA_LEVEL, 0) * 100 / scale, gauge.getIntProperty(BatteryManager.BATTERY_PROPERTY_CAPACITY),
                gauge.isCharging() || b.getIntExtra(BatteryManager.EXTRA_PLUGGED, 0) != 0,
                power.getCurrentThermalStatus(), red(c));
        try (FileWriter w = new FileWriter(tel, true)) { w.write(line + "\n"); } catch (IOException e) { Log.w(TAG, "muestra: " + e); }
    }

    private static String red(Context c) {
        ConnectivityManager m = (ConnectivityManager) c.getSystemService(Context.CONNECTIVITY_SERVICE);
        NetworkCapabilities n = m.getNetworkCapabilities(m.getActiveNetwork());
        return n == null ? "sin" : n.hasTransport(NetworkCapabilities.TRANSPORT_WIFI) ? "wifi"
                : n.hasTransport(NetworkCapabilities.TRANSPORT_CELLULAR) ? "movil" : "otra";
    }

    /** Lee solo lo nuevo de pes6.log para saber si se está en un partido (escena 8). */
    private static void escena(File log) {
        try (RandomAccessFile f = new RandomAccessFile(log, "r")) {
            long size = f.length();
            if (size < offset) offset = 0;
            byte[] b = new byte[64 << 10];
            f.seek(offset);
            for (int n; offset < size && (n = f.read(b)) > 0; ) {
                int cut = n;
                while (cut > 0 && b[cut - 1] != '\n') cut--;
                if (cut == 0) { if (n < b.length) return; cut = n; }  // línea a medio escribir: la próxima vez
                Matcher m = Resumen.ESCENA.matcher(new String(b, 0, cut, StandardCharsets.ISO_8859_1));
                while (m.find()) {
                    boolean now = m.group(1).equals("8");
                    if (inMatch && !now) ended = true;
                    inMatch = now;
                }
                offset += cut;
                f.seek(offset);
            }
        } catch (IOException e) {
            Log.w(TAG, "escena: " + e);
        }
    }

    static boolean enPartido(Context c) { return inMatch || partidoAbierto(c); }

    private static boolean partidoAbierto(Context c) {
        ActivityManager m = (ActivityManager) c.getSystemService(Context.ACTIVITY_SERVICE);
        java.util.List<ActivityManager.RunningAppProcessInfo> all = m.getRunningAppProcesses();
        if (all != null) for (ActivityManager.RunningAppProcessInfo p : all) if (p.processName.endsWith(":partido")) return true;
        return false;
    }

    // ---------------------------------------------------------------- resumen

    /** Resume una sesión ya terminada, una sola vez. */
    private static void cerrar(Context c, String name) {
        File tel = new File(c.getExternalFilesDir(null), name + ".tel");
        if (!tel.exists()) return;
        String[] head;
        try (BufferedReader r = new BufferedReader(new FileReader(tel))) {
            String s = r.readLine();
            head = s == null ? new String[0] : s.split(" ");
        } catch (IOException e) { return; }
        if (head.length < 3 || !head[1].matches("[0-9a-f]{16}") || !head[2].matches("\\d{1,9}")) return;
        String key = "hecho_" + name.replace(".ant", "");
        if (head[1].equals(prefs(c).getString(key, ""))) return;
        if (guardar(c, name, head[1], Integer.parseInt(head[2]), head.length > 3 ? head[3] : "anterior")) prefs(c).edit().putString(key, head[1]).commit();
    }

    /** pid < 0: la sesión sigue abierta; el resumen completo la reemplaza después. apk: con la que se jugó ("anterior" si no quedó anotada). */
    private static boolean guardar(Context c, String name, String id, int pid, String apk) {
        File dir = c.getExternalFilesDir(null), queue = cola(c);
        StringBuilder out = new StringBuilder("{\"v\":1");
        Resumen.campo(out, "telefono", telefono(c));
        Resumen.campo(out, "sesion", id);
        Resumen.campo(out, "tipo", name.startsWith("partido") ? "online" : "juego");
        Resumen.campo(out, "apk", Resumen.limpio(apk, 60));
        Resumen.campo(out, "marca", Resumen.limpio(Build.MANUFACTURER, 40));
        Resumen.campo(out, "modelo", Resumen.limpio(Build.MODEL, 40));
        out.append(",\"android\":").append(Build.VERSION.SDK_INT);
        if (pid >= 0 && Build.VERSION.SDK_INT >= 30) cierre(c, pid, out);
        File log = new File(dir, name + ".log");
        try {
            if (log.exists()) try (BufferedReader r = Files.newBufferedReader(log.toPath(), StandardCharsets.ISO_8859_1)) { Resumen.juego(r, out); }
            try (BufferedReader r = new BufferedReader(new FileReader(new File(dir, name + ".tel")))) { Resumen.equipo(r, out); }
            File[] old = queue.listFiles();
            if (old != null && old.length >= MAX_COLA) {
                java.util.Arrays.sort(old, java.util.Comparator.comparingLong(File::lastModified));
                old[0].delete();
            }
            File tmp = new File(c.getCacheDir(), id);
            Files.write(tmp.toPath(), out.append('}').toString().getBytes(StandardCharsets.UTF_8));
            return tmp.renameTo(new File(queue, id + ".json"));
        } catch (IOException e) {
            Log.w(TAG, "resumen: " + e);
            return false;
        }
    }

    /** Por qué se cerró, según Android (11 o más). */
    @android.annotation.TargetApi(30)
    private static void cierre(Context c, int pid, StringBuilder out) {
        ActivityManager m = (ActivityManager) c.getSystemService(Context.ACTIVITY_SERVICE);
        for (ApplicationExitInfo x : m.getHistoricalProcessExitReasons(null, pid, 1)) {
            out.append(",\"cierre\":{\"motivo\":").append(x.getReason()).append(",\"senal\":").append(x.getStatus());
            StringBuilder frames = new StringBuilder();
            if (x.getReason() == ApplicationExitInfo.REASON_CRASH_NATIVE)
                try (InputStream in = x.getTraceInputStream()) {
                    if (in != null) Resumen.pila(in, frames);
                } catch (IOException | RuntimeException e) {
                    Log.w(TAG, "informe del cierre: " + e);
                }
            if (x.getReason() == ApplicationExitInfo.REASON_ANR) {
                Resumen.campo(frames, "espera", Resumen.espera(x.getDescription()));
                try (InputStream in = x.getTraceInputStream()) {
                    if (in != null) Resumen.pegada(new BufferedReader(new java.io.InputStreamReader(in, StandardCharsets.UTF_8)), frames);
                } catch (IOException | RuntimeException e) {
                    Log.w(TAG, "traza del cierre: " + e);
                }
            }
            out.append(frames).append('}');
        }
    }

    static String version(Context c) {
        try (BufferedReader r = new BufferedReader(new java.io.InputStreamReader(c.getAssets().open("version.txt"), StandardCharsets.UTF_8))) {
            return Resumen.limpio(r.readLine(), 60).replaceAll("[ ()]", "");
        } catch (IOException e) { return ""; }
    }

    static boolean conocido(Context c) { return prefs(c).contains("telefono"); }

    static synchronized String telefono(Context c) {
        String id = prefs(c).getString("telefono", null);
        if (id == null) prefs(c).edit().putString("telefono", id = azar(16)).commit();
        return id;
    }

    static String azar(int bytes) {
        byte[] b = new byte[bytes];
        new SecureRandom().nextBytes(b);
        StringBuilder s = new StringBuilder();
        for (byte x : b) s.append(String.format("%02x", x));
        return s.toString();
    }

    // ---------------------------------------------------------------- envío

    private static File cola(Context c) {
        File d = new File(c.getFilesDir(), "registros");
        d.mkdirs();
        return d;
    }

    private static void vaciar(File dir) {
        File[] all = dir.listFiles();
        if (all != null) for (File f : all) f.delete();
    }

    private static void enviar(Context c) {
        File[] all = cola(c).listFiles();
        if (all == null) return;
        for (File f : all) {
            if (!permitido(c)) return;
            int code;
            try { code = pedir(c, "/v1/registro", Files.readAllBytes(f.toPath())); } catch (IOException e) { return; }
            if (code == 204 || code == 400 || code == 413) f.delete();  // 400 y 413: repetirlo no lo arregla
            else return;
        }
    }

    private static boolean borrar(Context c) {
        vaciar(cola(c));
        String id = prefs(c).getString("telefono", null);
        if (id == null) return true;
        try {
            if (!Comentarios.borrar(c, () -> pedir(c, "/v1/borrar", Comentarios.conLlave(c, "{\"telefono\":\"" + id + "\"}")) == 204)) return false;
        } catch (IOException e) { return false; }
        // Lo medido hasta ahora tampoco se manda: las sesiones a medias parten de cero.
        File dir = c.getExternalFilesDir(null);
        for (String n : new String[] {"pes6.ant.tel", "partido.ant.tel", "partido.tel", "pes6.tel"}) new File(dir, n).delete();
        ended = false;
        base = null;
        running = false;
        return true;
    }

    private static int pedir(Context c, String path, byte[] body) throws IOException { return pedir(c, path, body, null); }

    /** Prueba cada dirección de registros.txt: hay redes que no traducen el nombre. */
    static int pedir(Context c, String path, byte[] body, StringBuilder answer) throws IOException {
        IOException last = new IOException("sin direcciones");
        String hosts;
        try (InputStream in = c.getAssets().open("registros.txt")) { hosts = new String(leer(in), StandardCharsets.UTF_8); }
        for (String host : hosts.trim().split("\\s+")) {
            HttpsURLConnection h = null;
            try {
                h = (HttpsURLConnection) new java.net.URL("https://" + host + path).openConnection();
                h.setSSLSocketFactory(confianza(c).getSocketFactory());
                h.setHostnameVerifier((name, s) -> true);  // solo se confía en nuestro certificado, sea cual sea la dirección
                h.setConnectTimeout(8000);
                h.setReadTimeout(8000);
                h.setDoOutput(true);
                h.setUseCaches(false);
                h.setRequestProperty("Content-Type", "application/json");
                h.setRequestProperty("User-Agent", "pes6");  // el de fábrica lleva el modelo y la versión exacta
                h.setFixedLengthStreamingMode(body.length);
                try (OutputStream o = h.getOutputStream()) { o.write(body); }
                int code = h.getResponseCode();
                if (answer != null && code == 200) try (InputStream in = h.getInputStream()) { answer.append(new String(leer(in), StandardCharsets.UTF_8)); }
                return code;
            } catch (IOException e) {
                last = e;
            } catch (GeneralSecurityException e) {
                throw new IOException(e);
            } finally {
                if (h != null) h.disconnect();
            }
        }
        Log.i(TAG, "sin envío: " + last.getClass().getSimpleName());
        throw last;
    }

    private static byte[] leer(InputStream in) throws IOException {
        java.io.ByteArrayOutputStream o = new java.io.ByteArrayOutputStream();
        byte[] b = new byte[8192];
        for (int n; (n = in.read(b)) > 0; ) o.write(b, 0, n);
        return o.toByteArray();
    }

    private static SSLContext confianza(Context c) throws IOException, GeneralSecurityException {
        KeyStore ks = KeyStore.getInstance(KeyStore.getDefaultType());
        ks.load(null, null);
        try (InputStream in = c.getAssets().open("registros.crt")) {
            ks.setCertificateEntry("pes6", CertificateFactory.getInstance("X.509").generateCertificate(new ByteArrayInputStream(leer(in))));
        }
        TrustManagerFactory t = TrustManagerFactory.getInstance(TrustManagerFactory.getDefaultAlgorithm());
        t.init(ks);
        SSLContext ssl = SSLContext.getInstance("TLS");
        ssl.init(null, t.getTrustManagers(), null);
        return ssl;
    }
}

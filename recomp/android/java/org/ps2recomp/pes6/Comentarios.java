package org.ps2recomp.pes6;

import android.app.job.JobInfo;
import android.app.job.JobParameters;
import android.app.job.JobScheduler;
import android.app.job.JobService;
import android.content.ComponentName;
import android.content.Context;
import android.content.SharedPreferences;
import android.os.Build;
import android.util.Log;

import java.io.File;
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.util.Arrays;
import java.util.Comparator;
import java.util.List;

/**
 * Comentarios escritos en Aviso (docs/aviso.md). Primero quedan guardados en el teléfono; se envían al momento, al abrir la app o,
 * con la app cerrada, cuando Android avisa que hay internet. Cada uno lleva su número al azar: repetir un envío no lo duplica.
 * Al abrir la app también se piden las respuestas, con una llave que solo sale de aquí cifrada.
 */
public class Comentarios extends JobService {

    private static final int TRABAJO = 27711, MAX_COLA = 20;
    private static final long ESPERA_MS = 60_000, REINTENTO_MS = 600_000;
    private static final Object ENVIO = new Object();  // un envío a la vez, y nunca mientras se borran
    private static volatile Thread opening;

    // ---------------------------------------------------------------- cola

    private static File cola(Context c) {
        File d = new File(c.getFilesDir(), "comentarios");
        d.mkdirs();
        return d;
    }

    private static File[] pendientes(Context c) {
        File[] all = cola(c).listFiles();
        if (all == null) return new File[0];
        Arrays.sort(all, Comparator.comparingLong(File::lastModified));
        return all;
    }

    /** Lo deja listo para enviar; false si no se pudo guardar o si ya hay demasiados esperando. */
    static boolean guardar(Context c, String words) {
        if (pendientes(c).length >= MAX_COLA) return false;
        String id = Registros.azar(8);
        StringBuilder out = new StringBuilder("{\"v\":1");
        Resumen.campo(out, "telefono", Registros.telefono(c));
        Resumen.campo(out, "id", id);
        Resumen.campo(out, "apk", Registros.version(c));
        Resumen.campo(out, "marca", Resumen.limpio(Build.MANUFACTURER, 40));
        Resumen.campo(out, "modelo", Resumen.limpio(Build.MODEL, 40));
        out.append(",\"texto\":").append(Resumen.json(words)).append('}');
        try {
            File tmp = new File(c.getCacheDir(), id);
            Files.write(tmp.toPath(), out.toString().getBytes(StandardCharsets.UTF_8));
            if (!tmp.renameTo(new File(cola(c), id + ".json"))) return false;
        } catch (IOException e) {
            Log.w("Pes6Comentarios", "guardar: " + e);
            return false;
        }
        programar(c);
        return true;
    }

    /** Envía lo que haya, del más viejo al más nuevo. true si no quedó ninguno. Usa la red: nunca en el hilo de la pantalla. */
    static boolean enviar(Context c) {
        synchronized (ENVIO) {
            for (File f : pendientes(c)) {
                int code;
                try {
                    String body = new String(Files.readAllBytes(f.toPath()), StandardCharsets.UTF_8);
                    code = Registros.pedir(c, "/v1/comentario", conLlave(c, body), null);  // aquí y no al guardar: también para los de la 0.3
                } catch (IOException e) { return false; }
                if (code != 204 && code != 400 && code != 413) return false;  // 400 y 413: repetirlo no lo arregla
                f.delete();
            }
            return true;
        }
    }

    /** Al abrir la app: lo que quedó de otra vez, y si hay respuestas. */
    static void alAbrir(Context context) {
        Context c = context.getApplicationContext();
        if (pendientes(c).length > 0) programar(c);
        Thread t = new Thread(() -> { enviar(c); consultar(c); });
        opening = t;
        t.start();
    }

    /** Espera lo de alAbrir. Nunca en el hilo de la pantalla. */
    static void esperar() {
        Thread t = opening;
        try { if (t != null) t.join(); } catch (InterruptedException e) { Thread.currentThread().interrupt(); }
    }

    // ---------------------------------------------------------------- respuestas

    private static SharedPreferences prefs(Context c) { return c.getSharedPreferences("respuestas", Context.MODE_PRIVATE); }

    private static synchronized String llave(Context c) {
        String key = prefs(c).getString("llave", null);
        if (key == null) prefs(c).edit().putString("llave", key = Registros.azar(16)).commit();
        return key;
    }

    static byte[] conLlave(Context c, String body) {
        return ("{\"llave\":\"" + llave(c) + "\"," + body.substring(1)).getBytes(StandardCharsets.UTF_8);
    }

    /** Guarda la conversación en el teléfono. Quien nunca mandó nada no pregunta. Usa la red. */
    static void consultar(Context c) {
        synchronized (ENVIO) {
            if (!Registros.conocido(c)) return;
            StringBuilder answer = new StringBuilder();
            try {
                if (Registros.pedir(c, "/v1/respuestas", conLlave(c, "{\"telefono\":\"" + Registros.telefono(c) + "\"}"), answer) == 200)
                    prefs(c).edit().putString("hilo", answer.toString()).commit();
            } catch (IOException e) { Log.i("Pes6Comentarios", "respuestas: " + e.getClass().getSimpleName()); }
        }
    }

    static List<Respuestas.Mensaje> hilo(Context c) { return Respuestas.leer(prefs(c).getString("hilo", "")); }

    static boolean sinVer(Context c) {
        String id = Respuestas.ultima(hilo(c));
        return !id.isEmpty() && !id.equals(prefs(c).getString("vista", ""));
    }

    static void vista(Context c) { prefs(c).edit().putString("vista", Respuestas.ultima(hilo(c))).apply(); }

    /** Quita los que esperan y corre lo demás del borrado sin que se cuele un envío. */
    static boolean borrar(Context c, java.util.concurrent.Callable<Boolean> rest) throws IOException {
        synchronized (ENVIO) {
            for (File f : pendientes(c)) f.delete();
            try {
                boolean ok = rest.call();
                if (ok) prefs(c).edit().clear().commit();
                return ok;
            } catch (IOException e) { throw e; } catch (Exception e) { throw new IOException(e); }
        }
    }

    // ---------------------------------------------------------------- con la app cerrada

    private static void programar(Context c) {
        c.getSystemService(JobScheduler.class).schedule(new JobInfo.Builder(TRABAJO, new ComponentName(c, Comentarios.class))
                .setRequiredNetworkType(JobInfo.NETWORK_TYPE_ANY)
                .setMinimumLatency(ESPERA_MS)  // el envío directo va primero
                .setBackoffCriteria(REINTENTO_MS, JobInfo.BACKOFF_POLICY_EXPONENTIAL)
                .build());
    }

    @Override
    public boolean onStartJob(JobParameters p) {
        new Thread(() -> jobFinished(p, Registros.enPartido(this) || !enviar(this))).start();  // true: Android vuelve a intentar
        return true;
    }

    @Override
    public boolean onStopJob(JobParameters p) { return true; }
}

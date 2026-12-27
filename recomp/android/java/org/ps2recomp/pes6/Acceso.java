package org.ps2recomp.pes6;

import android.app.Activity;
import android.content.ActivityNotFoundException;
import android.content.Context;
import android.content.Intent;
import android.content.SharedPreferences;
import android.content.pm.PackageManager;
import android.net.Uri;
import android.os.Handler;
import android.os.Looper;
import android.system.ErrnoException;
import android.system.Os;
import android.util.Log;
import android.widget.LinearLayout;
import android.widget.Toast;

import java.io.BufferedReader;
import java.io.IOException;
import java.io.InputStreamReader;
import java.nio.charset.StandardCharsets;

/**
 * Interruptor de las APK de prueba. Solo existe si la APK trae assets/clave.txt: la normal no consulta nada.
 * Al abrir se pregunta el estado al servidor; sin respuesta vale el último conocido, así que una caída no bloquea a nadie.
 */
final class Acceso {

    private static final String TAG = "Pes6Acceso", INHABILITADA = "inhabilitada";
    private static final long ESPERA_MS = 4000;

    private Acceso() {}

    static String clave(Context c) {
        try (BufferedReader r = new BufferedReader(new InputStreamReader(c.getAssets().open("clave.txt"), StandardCharsets.UTF_8))) {
            String s = r.readLine();
            return s != null && s.trim().matches("[0-9a-f]{32}") ? s.trim() : null;
        } catch (IOException e) { return null; }
    }

    private static SharedPreferences prefs(Context c) { return c.getSharedPreferences("acceso", Context.MODE_PRIVATE); }

    static boolean inhabilitada(Context c) {
        String clave = clave(c);
        return clave != null && INHABILITADA.equals(prefs(c).getString(clave, ""));
    }

    /** Para el nativo: el saludo al servidor de salas lleva la clave, y es el servidor quien corta el online. */
    static void preparar(Context c) {
        String clave = clave(c);
        if (clave == null) return;
        try { Os.setenv("PES6_ACCESO", clave + "." + Registros.telefono(c), true); } catch (ErrnoException e) { Log.e(TAG, "PES6_ACCESO", e); }
    }

    static void entrar(Activity a, Runnable then) {
        String clave = clave(a);
        if (clave == null) { then.run(); return; }
        pantalla(a, Idioma.t("Comprobando la versión de prueba...", "Checking the test version..."), null);
        boolean[] done = {false};  // solo en el hilo de la pantalla
        Novedad[] nueva = {null};
        Runnable decide = () -> {
            if (done[0] || a.isFinishing() || a.isDestroyed()) return;
            done[0] = true;
            if (!inhabilitada(a)) { avisar(a, nueva[0], then); return; }
            pantalla(a, Idioma.t("Esta versión de prueba terminó.\nTus partidas guardadas siguen en el teléfono.",
                    "This test version has ended.\nYour saved games are still on the phone."), () -> entrar(a, then));
        };
        new Handler(Looper.getMainLooper()).postDelayed(decide, ESPERA_MS);
        new Thread(() -> {
            Novedad n = consultar(a.getApplicationContext(), clave);
            Comentarios.esperar();
            a.runOnUiThread(() -> { nueva[0] = n; decide.run(); });
        }).start();
    }

    private static Novedad consultar(Context c, String clave) {
        StringBuilder answer = new StringBuilder();
        try {
            String body = "{\"clave\":\"" + clave + "\",\"telefono\":\"" + Registros.telefono(c) + "\",\"version\":" + version(c) + "}";
            if (Registros.pedir(c, "/v1/acceso", body.getBytes(StandardCharsets.UTF_8), answer) != 200) return null;
        } catch (IOException e) { return null; }
        String s = answer.toString().split("\n", 2)[0];
        if (s.equals("activa") || s.equals("sin-online") || s.equals(INHABILITADA)) prefs(c).edit().putString(clave, s).commit();
        return Novedad.leer(answer.toString(), Idioma.t("es", "en").equals("en"));
    }

    static long version(Context c) {
        try { return c.getPackageManager().getPackageInfo(c.getPackageName(), 0).getLongVersionCode(); } catch (PackageManager.NameNotFoundException e) { return 1; }
    }

    /** La personal lleva la ISO y no está en el enlace: solo se le dice que hay una nueva. */
    private static void avisar(Activity a, Novedad n, Runnable then) {
        if (n == null) { then.run(); return; }
        boolean own = Dentro.hay(a.getPackageCodePath(), Dentro.ISO);
        IsoActivity.atras(a, then);
        LinearLayout box = Estilo.pagina(a, Idioma.t("Versión nueva", "New version"), n.nombre, own ? "" : Idioma.t(
                "Se instala encima y conserva tus partidas. No desinstales esta.", "It installs over this one and keeps your saves. Do not uninstall this one."));
        box.addView(Estilo.bloque(a, Idioma.t("Hay una versión nueva: ", "There is a new version: ") + n.nombre,
                n.texto + (own ? Idioma.t("\nEsta copia personal se actualiza aparte.", "\nThis personal copy is updated separately.") : "")));
        LinearLayout row = new LinearLayout(a);
        if (!own && !n.enlace.equals("-")) row.addView(Estilo.boton(a, Idioma.t("Descargar", "Download"), true, v -> {
            try {
                a.startActivity(new Intent(Intent.ACTION_VIEW, Uri.parse(n.enlace)).addCategory(Intent.CATEGORY_BROWSABLE));
            } catch (ActivityNotFoundException e) {
                Toast.makeText(a, Idioma.t("Este teléfono no tiene un navegador.", "This phone has no browser."), Toast.LENGTH_LONG).show();
            }
        }));
        row.addView(Estilo.boton(a, own ? Idioma.t("Continuar", "Continue") : Idioma.t("Ahora no", "Not now"), own, v -> then.run()));
        box.addView(row);
    }

    private static void pantalla(Activity a, String message, Runnable retry) {
        LinearLayout box = Estilo.pagina(a, "PES6", "", "");
        box.addView(Estilo.bloque(a, Idioma.t("Versión de prueba", "Test version"), message));
        if (retry != null) box.addView(Estilo.boton(a, Idioma.t("Volver a comprobar", "Check again"), true, v -> retry.run()));
    }
}

package org.ps2recomp.pes6;

import android.app.Activity;
import android.content.Context;
import android.content.SharedPreferences;
import android.os.Handler;
import android.os.Looper;
import android.system.ErrnoException;
import android.system.Os;
import android.util.Log;
import android.view.Gravity;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.TextView;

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
        Runnable decide = () -> {
            if (done[0] || a.isFinishing() || a.isDestroyed()) return;
            done[0] = true;
            if (!inhabilitada(a)) { then.run(); return; }
            pantalla(a, Idioma.t("Esta versión de prueba terminó.\nTus partidas guardadas siguen en el teléfono.",
                    "This test version has ended.\nYour saved games are still on the phone."), () -> entrar(a, then));
        };
        new Handler(Looper.getMainLooper()).postDelayed(decide, ESPERA_MS);
        new Thread(() -> {
            consultar(a.getApplicationContext(), clave);
            a.runOnUiThread(decide);
        }).start();
    }

    private static void consultar(Context c, String clave) {
        StringBuilder answer = new StringBuilder();
        try {
            String body = "{\"clave\":\"" + clave + "\",\"telefono\":\"" + Registros.telefono(c) + "\"}";
            if (Registros.pedir(c, "/v1/acceso", body.getBytes(StandardCharsets.UTF_8), answer) != 200) return;
        } catch (IOException e) { return; }
        String s = answer.toString();
        if (s.equals("activa") || s.equals("sin-online") || s.equals(INHABILITADA)) prefs(c).edit().putString(clave, s).commit();
    }

    private static void pantalla(Activity a, String message, Runnable retry) {
        LinearLayout box = new LinearLayout(a);
        box.setOrientation(LinearLayout.VERTICAL);
        box.setGravity(Gravity.CENTER);
        TextView text = new TextView(a);
        text.setGravity(Gravity.CENTER);
        text.setTextSize(20);
        text.setPadding(48, 0, 48, 48);
        text.setText(message);
        box.addView(text);
        if (retry != null) {
            Button b = new Button(a);
            b.setText(Idioma.t("Volver a comprobar", "Check again"));
            b.setOnClickListener(v -> retry.run());
            box.addView(b, new LinearLayout.LayoutParams(LinearLayout.LayoutParams.WRAP_CONTENT, LinearLayout.LayoutParams.WRAP_CONTENT));
        }
        a.setContentView(box);
    }
}

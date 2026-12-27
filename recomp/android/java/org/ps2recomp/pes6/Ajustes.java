package org.ps2recomp.pes6;

import android.app.Activity;
import android.app.ActivityManager;
import android.content.Context;
import android.content.SharedPreferences;
import android.os.Handler;
import android.os.Looper;
import android.system.ErrnoException;
import android.system.Os;
import android.util.Log;
import android.view.ContextThemeWrapper;
import android.view.Gravity;
import android.view.View;
import android.widget.FrameLayout;
import android.widget.LinearLayout;
import android.widget.TextView;

import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;

/**
 * Interruptor del mod, ajustes y créditos (docs/ajustes.md). Lo elegido llega al nativo como variables de entorno al abrir el juego: PES6_MODS y
 * PS2X_GS_SCALE. env.txt manda sobre esto.
 */
final class Ajustes {

    private static final int[] ESCALAS = {1, 2, 4};
    private static final int NORMAL = 2;
    private static String enUso;  // con lo que abrió el juego en este proceso; null si no ha abierto

    private Ajustes() {}

    // ---------------------------------------------------------------- lo elegido

    private static SharedPreferences prefs(Context c) { return c.getSharedPreferences("ajustes", Context.MODE_PRIVATE); }
    private static boolean mod(Context c) { return prefs(c).getBoolean("mod", true); }

    private static int escala(Context c) {
        int e = prefs(c).getInt("escala", NORMAL);
        for (int ok : ESCALAS) if (e == ok) return e;
        return NORMAL;
    }

    private static void guardar(Context c, boolean mod, int escala) { prefs(c).edit().putBoolean("mod", mod).putInt("escala", escala).commit(); }  // commit: el partido online lo lee desde otro proceso
    static void sinMod(Context c) { guardar(c, false, escala(c)); }
    private static String firma(Context c) { return mod(c) + " " + escala(c); }
    private static boolean traeMod(Context c) { return Dentro.hay(c.getPackageCodePath(), Dentro.MOD); }

    // ---------------------------------------------------------------- el mod: se copia de la APK a su propia carpeta, no a "mods"

    private static File carpeta(Context c) { return new File(c.getExternalFilesDir(null), "mod-incluido"); }
    private static File zip(Context c) { return new File(carpeta(c), "pes6-2026.zip"); }
    private static String marca(Dentro d) { return d.largo + " " + Long.toHexString(d.crc); }

    static boolean modListo(Context c) {
        if (!mod(c)) return true;
        try (Dentro d = Dentro.abrir(c.getPackageCodePath(), Dentro.MOD)) {
            return d == null || zip(c).length() == d.largo && marca(d).equals(prefs(c).getString("copiado", ""));
        } catch (IOException e) { return false; }
    }

    static boolean copiarMod(Context c) {
        File part = new File(carpeta(c), "pes6-2026.part");
        try (Dentro d = Dentro.abrir(c.getPackageCodePath(), Dentro.MOD)) {
            if (d == null) return true;
            carpeta(c).mkdirs();
            try (FileOutputStream out = new FileOutputStream(part)) {
                byte[] buffer = new byte[1 << 18];
                for (int r; (r = d.in.read(buffer)) > 0; ) out.write(buffer, 0, r);
                out.getFD().sync();
            }
            if (part.length() != d.largo || !part.renameTo(zip(c))) throw new IOException("copia incompleta");
            return prefs(c).edit().putString("copiado", marca(d)).commit();
        } catch (IOException | RuntimeException e) {
            Log.e("Pes6Ajustes", "mod", e);
            part.delete();
            return false;
        }
    }

    // ---------------------------------------------------------------- hacia el juego

    static void aplicar(Activity a) {
        try {
            Os.setenv("PS2X_GS_SCALE", String.valueOf(escala(a)), true);
            // Sin mod, una carpeta que no existe: "original" es sin cambios aunque haya un .zip en "mods". Una APK sin mod sigue usando "mods".
            if (traeMod(a)) Os.setenv("PES6_MODS", mod(a) ? carpeta(a).getPath() : new File(carpeta(a), "ninguno").getPath(), true);
        } catch (ErrnoException e) { Log.e("Pes6Ajustes", "setenv", e); }
        if (!(a instanceof MatchActivity)) enUso = firma(a);
    }

    /** Con el juego ya abierto, los ajustes nuevos piden cerrarlo: el nativo los lee una sola vez. */
    static void revisar(Activity a, Runnable then) {
        if (enUso == null || enUso.equals(firma(a))) { then.run(); return; }
        LinearLayout box = Estilo.pagina(a, Idioma.t("AJUSTES", "SETTINGS"), "", "");
        box.addView(Estilo.bloque(a, Idioma.t("EL JUEGO YA ESTÁ ABIERTO", "THE GAME IS ALREADY OPEN"), Idioma.t(
                "Para usar los ajustes nuevos hay que cerrarlo y volver a abrir la app. Se pierde lo que no hayas guardado.",
                "To use the new settings, it has to be closed and the app opened again. Anything you have not saved is lost.")));
        LinearLayout row = new LinearLayout(a);
        row.addView(Estilo.boton(a, Idioma.t("SEGUIR COMO ESTABA", "KEEP PLAYING AS BEFORE"), true, v -> {
            String[] was = enUso.split(" ");
            guardar(a, Boolean.parseBoolean(was[0]), Integer.parseInt(was[1]));
            then.run();
        }));
        row.addView(Estilo.boton(a, Idioma.t("CERRAR EL JUEGO", "CLOSE THE GAME"), false, v -> {
            for (ActivityManager.AppTask t : ((ActivityManager) a.getSystemService(Context.ACTIVITY_SERVICE)).getAppTasks()) t.finishAndRemoveTask();
            // Primero las pantallas: si el proceso muere antes, Android las vuelve a abrir.
            new Handler(Looper.getMainLooper()).postDelayed(() -> android.os.Process.killProcess(android.os.Process.myPid()), 700);
        }));
        box.addView(row);
    }

    // ---------------------------------------------------------------- pantallas

    /** El interruptor del mod, para la primera pantalla; null si la APK no lo trae. */
    static View interruptor(Activity a) {
        if (!traeMod(a)) return null;
        LinearLayout row = Estilo.fila(a, "PES 2026", 150);
        TextView t = Estilo.texto(a, "", 16, Estilo.INK, false);
        t.setPadding(Estilo.dp(a, 14), 0, Estilo.dp(a, 8), 0);
        row.setGravity(Gravity.CENTER_VERTICAL);
        row.addView(t, new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1));
        Interruptor s = new Interruptor(a, mod(a));
        LinearLayout.LayoutParams p = new LinearLayout.LayoutParams(Estilo.dp(a, 116), Estilo.dp(a, 44));
        p.setMargins(0, Estilo.dp(a, 4), Estilo.dp(a, 6), Estilo.dp(a, 4));
        row.addView(s, p);
        Runnable tell = () -> t.setText(s.isSelected() ? Idioma.t("Online: juegas con quienes también lo usan", "Online: you play others who use it too")
                : Idioma.t("Online: juegas con quienes no lo usan", "Online: you play others without it"));
        tell.run();
        row.setOnClickListener(v -> {
            guardar(a, !s.isSelected(), escala(a));
            s.setSelected(mod(a));
            tell.run();
        });
        return row;
    }

    private static String ayudaEscala(int e) {
        return e == 1 ? Idioma.t("x1: como en la PS2. Para teléfonos modestos.", "x1: same as the PS2. For modest phones.")
                : e == NORMAL ? Idioma.t("x2: la recomendada.", "x2: recommended.")
                : Idioma.t("x4: sin medir todavía. Exige más al teléfono y lo calienta más.", "x4: not measured yet. Works the phone harder and heats it more.");
    }

    static void mostrar(Activity a, Runnable back) {
        IsoActivity.atras(a, back);
        LinearLayout box = Estilo.pagina(a, Idioma.t("AJUSTES", "SETTINGS"), "", ayudaEscala(escala(a)));
        String[] names = new String[ESCALAS.length];
        int chosen = 0;
        for (int i = 0; i < names.length; i++) {
            names[i] = "x" + ESCALAS[i];
            if (ESCALAS[i] == escala(a)) chosen = i;
        }
        box.addView(Estilo.opciones(a, Idioma.t("RESOLUCIÓN", "RESOLUTION"), names, chosen, i -> {
            guardar(a, mod(a), ESCALAS[i]);
            Estilo.ayuda(a, ayudaEscala(ESCALAS[i]));
        }));
        LinearLayout voices = Estilo.fila(a, Idioma.t("RELATOS", "COMMENTARY"), 150);
        TextView soon = Estilo.texto(a, Idioma.t("Próximamente.", "Coming soon."), 16, 0xFF6E6A66, false);
        soon.setPadding(Estilo.dp(a, 14), Estilo.dp(a, 14), Estilo.dp(a, 14), Estilo.dp(a, 14));
        voices.addView(soon);
        box.addView(voices);
        box.addView(Estilo.boton(a, Idioma.t("VOLVER", "BACK"), true, v -> back.run()));
    }

    static void creditos(Activity a, Runnable back) {
        IsoActivity.atras(a, back);
        LinearLayout box = Estilo.pagina(a, Idioma.t("CRÉDITOS", "CREDITS"), "",
                Idioma.t("Gracias a quienes hicieron posible este proyecto.", "Thanks to everyone who made this project possible."));
        credito(a, box, Idioma.t("RECOMPILACIÓN DE PS2", "PS2 RECOMPILATION"), Idioma.t("PS2Recomp, de ran-j y colaboradores.", "PS2Recomp, by ran-j and contributors."));
        credito(a, box, "PES6 RECOMP", Idioma.t("pes6-recomp, de kilnan.", "pes6-recomp, by kilnan."));
        credito(a, box, Idioma.t("TEXTOS HD", "HD TEXT"), Idioma.HD_TEXT);
        TextView author = Estilo.texto(a, Idioma.t("Port creado por Haveni", "Port created by Haveni"), 20, Estilo.GOLD, true);
        author.setPadding(Estilo.dp(a, 30), Estilo.dp(a, 10), Estilo.dp(a, 30), Estilo.dp(a, 10));
        author.setBackground(Estilo.placa(a));
        FrameLayout foot = new FrameLayout(a);  // la firma al centro y VOLVER a la izquierda, en la misma línea
        foot.setPadding(0, Estilo.dp(a, 8), 0, 0);
        foot.addView(Estilo.boton(a, Idioma.t("VOLVER", "BACK"), true, v -> back.run()),
                new FrameLayout.LayoutParams(FrameLayout.LayoutParams.WRAP_CONTENT, FrameLayout.LayoutParams.WRAP_CONTENT, Gravity.START | Gravity.CENTER_VERTICAL));
        foot.addView(author, new FrameLayout.LayoutParams(FrameLayout.LayoutParams.WRAP_CONTENT, FrameLayout.LayoutParams.WRAP_CONTENT, Gravity.CENTER));
        box.addView(foot, new LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT));
    }

    private static void credito(Activity a, LinearLayout box, String title, String body) {
        LinearLayout row = Estilo.fila(a, title, 200);
        TextView t = Estilo.texto(a, body, 16, Estilo.INK, false);
        t.setPadding(Estilo.dp(a, 14), Estilo.dp(a, 9), Estilo.dp(a, 10), Estilo.dp(a, 9));
        row.addView(t);
        box.addView(row);
    }
}

package org.ps2recomp.pes6;

import android.app.Activity;
import android.content.Context;
import android.content.SharedPreferences;
import android.text.Editable;
import android.text.InputFilter;
import android.text.InputType;
import android.text.TextWatcher;
import android.view.Gravity;
import android.view.View;
import android.view.ViewGroup.LayoutParams;
import android.view.WindowManager;
import android.view.inputmethod.EditorInfo;
import android.widget.EditText;
import android.widget.LinearLayout;
import android.widget.TextView;
import android.widget.Toast;

import java.io.IOException;
import java.io.InputStream;
import java.util.List;

/** Aviso al abrir una APK de prueba: estado, interruptor del mod, ajustes, comentarios y créditos (docs/aviso.md). Solo si trae assets/aviso.txt. */
final class Aviso {

    private static final int MAX = 500;  // TEXT_MAX de server/registros.py

    private final Activity a;
    private final Runnable play;
    private String draft = "";

    private Aviso(Activity a, Runnable play) { this.a = a; this.play = play; }

    static void mostrar(Activity a, Runnable play) {
        try (InputStream in = a.getAssets().open("aviso.txt")) { new Aviso(a, play).oficial(); } catch (IOException e) { play.run(); }
    }

    // ---------------------------------------------------------------- pantallas

    /** Una vez por versión, antes de todo lo demás: otras páginas resuben la APK. */
    private void oficial() {
        SharedPreferences prefs = a.getSharedPreferences("aviso", Context.MODE_PRIVATE);
        long version = Acceso.version(a);
        if (prefs.getLong("oficial", 0) == version) { inicio(); return; }
        IsoActivity.atras(a, null);
        LinearLayout box = Estilo.pagina(a, Idioma.t("PES6 para Android", "PES6 for Android"), "", "");
        box.addView(Estilo.bloque(a, Idioma.t("Beta gratis, por haveniiii", "Free beta, by haveniiii"), Idioma.t("Si pagaste o la bajaste de otra página, no es oficial.",
                "If you paid for it or downloaded it from another site, it is not official.")));
        box.addView(Estilo.boton(a, Idioma.t("Entendido", "Got it"), true, v -> {
            prefs.edit().putLong("oficial", version).apply();
            inicio();
        }));
    }

    private void inicio() {
        if (Comentarios.sinVer(a)) { comentario(); return; }
        IsoActivity.atras(a, null);
        LinearLayout box = Estilo.pagina(a, Idioma.t("PES6 para Android", "PES6 for Android"), Dentro.hay(a.getPackageCodePath(), Dentro.ISO) ? "" : Idioma.t("Versión de prueba", "Test version"), Acceso.clave(a) == null ? ""
                : Idioma.t("Al abrir, consulta si esta versión sigue activa y si hay respuestas a tus comentarios.", "On start, it checks whether this version is still active and for replies to your feedback."));
        box.setOrientation(LinearLayout.HORIZONTAL);
        box.setGravity(Gravity.CENTER_VERTICAL);
        LinearLayout info = new LinearLayout(a), menu = new LinearLayout(a);
        info.setOrientation(LinearLayout.VERTICAL);
        menu.setOrientation(LinearLayout.VERTICAL);
        info.addView(Estilo.bloque(a, Idioma.t("Estado", "Status"), Idioma.t(
                "Versión de prueba, jugable. Falta comprobar el rendimiento y el online en más teléfonos.",
                "Playable test version. Performance and online play still need testing on more phones.")));
        View mod = Ajustes.interruptor(a);
        if (mod != null) info.addView(mod);
        opcion(menu, Idioma.t("Jugar", "Play"), true, play);
        opcion(menu, Idioma.t("Ajustes", "Settings"), false, () -> Ajustes.mostrar(a, this::inicio));
        opcion(menu, Idioma.t("Enviar comentario", "Send feedback"), false, this::comentario);
        opcion(menu, Idioma.t("Créditos", "Credits"), false, () -> Ajustes.creditos(a, this::inicio));
        box.addView(info, new LinearLayout.LayoutParams(0, LayoutParams.WRAP_CONTENT, 1));
        LinearLayout.LayoutParams p = new LinearLayout.LayoutParams(0, LayoutParams.WRAP_CONTENT, 1);
        p.leftMargin = Estilo.dp(a, 24);
        box.addView(menu, p);
    }

    private void opcion(LinearLayout menu, String name, boolean main, Runnable go) {
        menu.addView(Estilo.boton(a, name, main, v -> go.run()), new LinearLayout.LayoutParams(LayoutParams.MATCH_PARENT, Estilo.dp(a, 52)));
    }

    /** Si hay respuestas, arriba va la conversación y el cuadro sirve para contestar. */
    private void comentario() {
        IsoActivity.atras(a, this::inicio);
        List<Respuestas.Mensaje> talk = Comentarios.hilo(a);
        boolean reply = !talk.isEmpty();
        LinearLayout box = Estilo.pagina(a, reply ? Idioma.t("Respuesta a tu comentario", "Reply to your feedback") : Idioma.t("Enviar comentario", "Send feedback"), "", Idioma.t(
                "Sin internet, el comentario queda guardado y se envía solo después.", "Without internet, your feedback is saved and sent later."));
        View stored = Estilo.bloque(a, Idioma.t("Qué se guarda", "What is stored"), Idioma.t(
                "Por 30 días: tu texto y las respuestas que te enviemos, la fecha, la marca y el modelo del teléfono, la versión de la app, un "
                + "número al azar que identifica este teléfono y una clave al azar para que solo él lea las respuestas. No se guarda tu IP. No escribas nombres, teléfonos, correos ni claves.",
                "For 30 days: your text and our replies to you, the date, the phone brand and model, the app version, a random number that "
                + "identifies this phone and a random key so that only it can read the replies. Your IP is not stored. Do not include names, phone numbers, emails or passwords."));
        if (reply) {
            for (Respuestas.Mensaje m : talk) box.addView(Estilo.bloque(a, m.nuestro ? Idioma.t("Respuesta", "Reply") : Idioma.t("Tú", "You"), m.texto));
            Comentarios.vista(a);
            box.setFocusableInTouchMode(true);
            box.requestFocus();  // si lo toma el cuadro de texto, la pantalla baja sola y no se ve la respuesta
        } else box.addView(stored);
        EditText edit = new EditText(a);
        edit.setInputType(InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_FLAG_MULTI_LINE | InputType.TYPE_TEXT_FLAG_CAP_SENTENCES);
        edit.setFilters(new InputFilter[] {new InputFilter.LengthFilter(MAX)});
        edit.setGravity(Gravity.TOP);
        edit.setMinLines(3);
        edit.setMaxLines(5);
        edit.setHintTextColor(0xFF6E6A66);
        edit.setHint(reply ? Idioma.t("Contesta aquí, si quieres.", "Answer here, if you like.") : Idioma.t("¿Qué pasó y en qué parte del juego?", "What happened, and where in the game?"));
        edit.setBackground(Estilo.barra(a, 0xFFFFFFFF, 0xFFE4E5E3));
        edit.setPadding(Estilo.dp(a, 12), Estilo.dp(a, 10), Estilo.dp(a, 12), Estilo.dp(a, 10));
        Estilo.letra(a, edit, draft, 19, Estilo.INK, false);
        edit.setTextScaleX(.9f);
        edit.setImeOptions(EditorInfo.IME_FLAG_NO_EXTRACT_UI);  // sin el editor a pantalla completa de Android
        a.getWindow().setSoftInputMode(WindowManager.LayoutParams.SOFT_INPUT_ADJUST_RESIZE);
        edit.setSelection(draft.length());
        box.addView(edit, new LinearLayout.LayoutParams(LayoutParams.MATCH_PARENT, LayoutParams.WRAP_CONTENT));
        TextView count = Estilo.texto(a, draft.length() + " / " + MAX, 16, Estilo.INK, true);
        count.setGravity(Gravity.END);
        box.addView(count, new LinearLayout.LayoutParams(LayoutParams.MATCH_PARENT, LayoutParams.WRAP_CONTENT));
        edit.addTextChangedListener(new TextWatcher() {
            @Override public void beforeTextChanged(CharSequence s, int b, int c, int d) {}
            @Override public void onTextChanged(CharSequence s, int b, int c, int d) {}
            @Override public void afterTextChanged(Editable s) { draft = s.toString(); count.setText(s.length() + " / " + MAX); }
        });
        LinearLayout row = new LinearLayout(a);
        row.addView(Estilo.boton(a, Idioma.t("Enviar", "Send"), true, v -> enviar()));
        row.addView(Estilo.boton(a, reply ? Idioma.t("Ahora no", "Not now") : Idioma.t("Volver", "Back"), false, v -> inicio()));
        box.addView(row);
        if (reply) box.addView(stored);
    }

    private void enviar() {
        String words = draft.trim();
        Context c = a.getApplicationContext();
        if (words.isEmpty()) { decir(Idioma.t("Escribe algo antes de enviar.", "Write something before sending.")); return; }
        if (!Registros.disponible(c)) { decir(Idioma.t("Esta versión no envía comentarios.", "This version does not send feedback.")); return; }
        if (!Comentarios.guardar(c, words)) {
            decir(Idioma.t("No se pudo guardar. Tu texto sigue aquí.", "It could not be saved. Your text is still here."));
            return;
        }
        draft = "";
        inicio();
        decir(Idioma.t("Enviando...", "Sending..."));
        new Thread(() -> {
            boolean ok = Comentarios.enviar(c);
            if (ok) Comentarios.consultar(c);  // para que lo recién escrito salga en la conversación
            // Puede llegar con el juego ya abierto: solo avisa, no cambia la pantalla.
            a.runOnUiThread(() -> Toast.makeText(c, ok ? Idioma.t("Comentario enviado. ¡Gracias!", "Feedback sent. Thank you!")
                    : Idioma.t("Comentario guardado. Se enviará solo cuando se pueda.", "Feedback saved. It will be sent automatically when possible."), Toast.LENGTH_LONG).show());
        }).start();
    }

    // ---------------------------------------------------------------- piezas

    private void decir(String s) { Toast.makeText(a, s, Toast.LENGTH_LONG).show(); }
}

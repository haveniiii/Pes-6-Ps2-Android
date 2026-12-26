package org.ps2recomp.pes6;

import android.app.Activity;
import android.content.ActivityNotFoundException;
import android.content.Context;
import android.content.Intent;
import android.graphics.BitmapFactory;
import android.net.Uri;
import android.text.Editable;
import android.text.InputFilter;
import android.text.InputType;
import android.text.TextWatcher;
import android.view.Gravity;
import android.view.View;
import android.view.ViewGroup.LayoutParams;
import android.widget.EditText;
import android.widget.ImageView;
import android.widget.LinearLayout;
import android.widget.TextView;
import android.widget.Toast;

import java.io.IOException;
import java.io.InputStream;

/** Aviso al abrir una APK de prueba: estado, objetivo, enlace a GitHub y comentarios (docs/aviso.md). Solo si trae assets/github.png. */
final class Aviso {

    private static final String PERFIL = "https://github.com/haveniiii";
    private static final int MAX = 500;  // TEXT_MAX de server/registros.py

    private final Activity a;
    private final Runnable play;
    private String draft = "";
    private boolean sending;

    private Aviso(Activity a, Runnable play) { this.a = a; this.play = play; }

    static void mostrar(Activity a, Runnable play) {
        try (InputStream in = a.getAssets().open("github.png")) { new Aviso(a, play).inicio(); } catch (IOException e) { play.run(); }
    }

    // ---------------------------------------------------------------- pantallas

    private void inicio() {
        LinearLayout box = Estilo.pagina(a);
        box.addView(Estilo.texto(a, Idioma.t("PES6 para Android", "PES6 for Android"), 26, Estilo.WHITE, true));
        box.addView(Estilo.texto(a, Idioma.t("VERSIÓN DE PRUEBA", "TEST VERSION"), 13, Estilo.GOLD, true));
        box.addView(bloque(Idioma.t("Estado", "Status"), Idioma.t(
                "Ya se puede jugar: partidos, copas, ligas y online. Aún puede haber tirones, cierres o detalles visuales.",
                "It is playable: matches, cups, leagues and online. There may still be stutters, crashes or visual glitches.")));
        box.addView(bloque(Idioma.t("Objetivo", "Goal"), Idioma.t(
                "Saber cómo funciona en distintos teléfonos. Juega como siempre y cuéntanos qué falla.",
                "Learn how it runs on different phones. Play as usual and tell us what goes wrong.")));
        LinearLayout row = new LinearLayout(a);
        row.setGravity(Gravity.CENTER_VERTICAL);
        row.setPadding(0, Estilo.dp(a, 18), 0, 0);
        row.addView(Estilo.boton(a, Idioma.t("JUGAR", "PLAY"), true, v -> play.run()));
        row.addView(Estilo.boton(a, Idioma.t("Enviar comentario", "Send feedback"), false, v -> comentario()));
        row.addView(github());
        box.addView(row);
        if (Acceso.clave(a) != null)
            box.addView(pie(Idioma.t("Al abrir, consulta si esta versión de prueba sigue activa.", "On start, it checks whether this test version is still active.")));
        box.addView(pie(Idioma.HD_TEXT));
    }

    private void comentario() {
        LinearLayout box = Estilo.pagina(a);
        box.addView(Estilo.texto(a, Idioma.t("Enviar comentario", "Send feedback"), 22, Estilo.WHITE, true));
        TextView note = Estilo.texto(a, Idioma.t(
                "No escribas nombres, teléfonos, correos ni claves. Se envía con el modelo del teléfono y se borra a los 30 días.",
                "Do not include names, phone numbers, emails or passwords. It is sent with the phone model and deleted after 30 days."), 13, Estilo.SOFT, false);
        note.setPadding(0, Estilo.dp(a, 4), 0, Estilo.dp(a, 10));
        box.addView(note);
        EditText edit = new EditText(a);
        edit.setInputType(InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_FLAG_MULTI_LINE | InputType.TYPE_TEXT_FLAG_CAP_SENTENCES);
        edit.setFilters(new InputFilter[] {new InputFilter.LengthFilter(MAX)});
        edit.setGravity(Gravity.TOP);
        edit.setMinLines(4);
        edit.setMaxLines(6);
        edit.setTextSize(16);
        edit.setTextColor(Estilo.WHITE);
        edit.setHintTextColor(0xFF8A909C);
        edit.setHint(Idioma.t("¿Qué pasó y en qué parte del juego?", "What happened, and where in the game?"));
        edit.setBackground(Estilo.fondo(0xFF23262E, 0xFF4A505C, 8));
        edit.setPadding(Estilo.dp(a, 12), Estilo.dp(a, 10), Estilo.dp(a, 12), Estilo.dp(a, 10));
        edit.setText(draft);
        edit.setSelection(draft.length());
        box.addView(edit, new LinearLayout.LayoutParams(LayoutParams.MATCH_PARENT, LayoutParams.WRAP_CONTENT));
        TextView count = Estilo.texto(a, draft.length() + " / " + MAX, 12, Estilo.SOFT, false);
        count.setGravity(Gravity.END);
        box.addView(count, new LinearLayout.LayoutParams(LayoutParams.MATCH_PARENT, LayoutParams.WRAP_CONTENT));
        edit.addTextChangedListener(new TextWatcher() {
            @Override public void beforeTextChanged(CharSequence s, int b, int c, int d) {}
            @Override public void onTextChanged(CharSequence s, int b, int c, int d) {}
            @Override public void afterTextChanged(Editable s) { draft = s.toString(); count.setText(s.length() + " / " + MAX); }
        });
        LinearLayout row = new LinearLayout(a);
        row.setPadding(0, Estilo.dp(a, 8), 0, 0);
        row.addView(Estilo.boton(a, Idioma.t("ENVIAR", "SEND"), true, v -> enviar()));
        row.addView(Estilo.boton(a, Idioma.t("Volver", "Back"), false, v -> inicio()));
        box.addView(row);
    }

    private void enviar() {
        String words = draft.trim();
        if (sending) return;
        if (words.isEmpty()) { decir(Idioma.t("Escribe algo antes de enviar.", "Write something before sending.")); return; }
        sending = true;
        decir(Idioma.t("Enviando...", "Sending..."));
        Context c = a.getApplicationContext();
        new Thread(() -> {
            int code = Registros.comentar(c, words);
            a.runOnUiThread(() -> {
                sending = false;
                if (a.isFinishing() || a.isDestroyed()) return;
                if (code == 204) {
                    draft = "";
                    decir(Idioma.t("Comentario enviado. ¡Gracias!", "Feedback sent. Thank you!"));
                    inicio();
                } else if (code == 429) decir(Idioma.t("Ya enviaste varios. Prueba más tarde.", "You have sent several already. Try again later."));
                else decir(Idioma.t("No se pudo enviar. Tu texto sigue aquí.", "It could not be sent. Your text is still here."));
            });
        }).start();
    }

    // ---------------------------------------------------------------- piezas

    private void decir(String s) { Toast.makeText(a, s, Toast.LENGTH_LONG).show(); }

    private TextView pie(String s) {
        TextView t = Estilo.texto(a, s, 11, 0xFF8A909C, false);
        t.setPadding(0, Estilo.dp(a, 10), 0, 0);
        return t;
    }

    private View bloque(String title, String body) {
        LinearLayout b = new LinearLayout(a);
        b.setOrientation(LinearLayout.VERTICAL);
        b.setPadding(0, Estilo.dp(a, 14), 0, 0);
        b.addView(Estilo.texto(a, title, 14, Estilo.GOLD, true));
        b.addView(Estilo.texto(a, body, 16, Estilo.WHITE, false));
        return b;
    }

    private View github() {
        LinearLayout b = new LinearLayout(a);
        b.setGravity(Gravity.CENTER_VERTICAL);
        b.setMinimumHeight(Estilo.dp(a, 48));
        b.setPadding(Estilo.dp(a, 8), 0, Estilo.dp(a, 8), 0);
        ImageView logo = new ImageView(a);
        try (InputStream in = a.getAssets().open("github.png")) { logo.setImageBitmap(BitmapFactory.decodeStream(in)); } catch (IOException e) { /* queda el nombre */ }
        b.addView(logo, new LinearLayout.LayoutParams(Estilo.dp(a, 30), Estilo.dp(a, 30)));
        TextView name = Estilo.texto(a, "haveniiii", 16, Estilo.WHITE, true);
        name.setPadding(Estilo.dp(a, 10), 0, 0, 0);
        b.addView(name);
        b.setContentDescription("GitHub: haveniiii");
        return Estilo.tocable(a, b, v -> {
            try { a.startActivity(new Intent(Intent.ACTION_VIEW, Uri.parse(PERFIL))); } catch (ActivityNotFoundException e) { decir(PERFIL); }
        });
    }
}

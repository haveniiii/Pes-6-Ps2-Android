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
        IsoActivity.atras(a, null);
        LinearLayout box = Estilo.pagina(a, Idioma.t("PES6 PARA ANDROID", "PES6 FOR ANDROID"), Dentro.hay(a.getPackageCodePath(), Dentro.ISO) ? "PERSONAL" : Idioma.t("VERSIÓN DE PRUEBA", "TEST VERSION"), Acceso.clave(a) == null ? ""
                : Idioma.t("Al abrir, consulta si esta versión de prueba sigue activa.", "On start, it checks whether this test version is still active."));
        box.addView(Estilo.bloque(a, Idioma.t("ESTADO", "STATUS"), Idioma.t(
                "Ya se puede jugar: partidos, copas, ligas y online. Aún puede haber tirones, cierres o detalles visuales.",
                "It is playable: matches, cups, leagues and online. There may still be stutters, crashes or visual glitches.")));
        box.addView(Estilo.bloque(a, Idioma.t("OBJETIVO", "GOAL"), Idioma.t(
                "Probarlo en distintos teléfonos. Juega como siempre y dinos qué falla.",
                "Learn how it runs on different phones. Play as usual and tell us what goes wrong.")));
        View mod = Ajustes.interruptor(a);
        if (mod != null) box.addView(mod);
        LinearLayout row = new LinearLayout(a);
        row.setGravity(Gravity.CENTER_VERTICAL);
        row.addView(Estilo.boton(a, Idioma.t("JUGAR", "PLAY"), true, v -> play.run()));
        row.addView(Estilo.boton(a, Idioma.t("AJUSTES", "SETTINGS"), false, v -> Ajustes.mostrar(a, this::inicio)));
        row.addView(Estilo.boton(a, Idioma.t("ENVIAR COMENTARIO", "SEND FEEDBACK"), false, v -> comentario()));
        row.addView(github());
        box.addView(row);
    }

    private void comentario() {
        IsoActivity.atras(a, this::inicio);
        LinearLayout box = Estilo.pagina(a, Idioma.t("ENVIAR COMENTARIO", "SEND FEEDBACK"), "", Idioma.t(
                "Se envía con el modelo del teléfono y se borra a los 30 días.", "It is sent with the phone model and deleted after 30 days."));
        box.addView(Estilo.bloque(a, Idioma.t("SIN DATOS PERSONALES", "NO PERSONAL DATA"), Idioma.t(
                "No escribas nombres, teléfonos, correos ni claves.", "Do not include names, phone numbers, emails or passwords.")));
        EditText edit = new EditText(a);
        edit.setInputType(InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_FLAG_MULTI_LINE | InputType.TYPE_TEXT_FLAG_CAP_SENTENCES);
        edit.setFilters(new InputFilter[] {new InputFilter.LengthFilter(MAX)});
        edit.setGravity(Gravity.TOP);
        edit.setMinLines(3);
        edit.setMaxLines(5);
        edit.setTextSize(16);
        edit.setTextColor(Estilo.INK);
        edit.setHintTextColor(0xFF6E6A66);
        edit.setHint(Idioma.t("¿Qué pasó y en qué parte del juego?", "What happened, and where in the game?"));
        edit.setBackground(Estilo.barra(a, 0xFFFFFFFF, 0xFFE4E5E3));
        edit.setPadding(Estilo.dp(a, 12), Estilo.dp(a, 10), Estilo.dp(a, 12), Estilo.dp(a, 10));
        edit.setText(draft);
        edit.setSelection(draft.length());
        box.addView(edit, new LinearLayout.LayoutParams(LayoutParams.MATCH_PARENT, LayoutParams.WRAP_CONTENT));
        TextView count = Estilo.texto(a, draft.length() + " / " + MAX, 13, Estilo.INK, true);
        count.setGravity(Gravity.END);
        box.addView(count, new LinearLayout.LayoutParams(LayoutParams.MATCH_PARENT, LayoutParams.WRAP_CONTENT));
        edit.addTextChangedListener(new TextWatcher() {
            @Override public void beforeTextChanged(CharSequence s, int b, int c, int d) {}
            @Override public void onTextChanged(CharSequence s, int b, int c, int d) {}
            @Override public void afterTextChanged(Editable s) { draft = s.toString(); count.setText(s.length() + " / " + MAX); }
        });
        LinearLayout row = new LinearLayout(a);
                row.addView(Estilo.boton(a, Idioma.t("ENVIAR", "SEND"), true, v -> enviar()));
        row.addView(Estilo.boton(a, Idioma.t("VOLVER", "BACK"), false, v -> inicio()));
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

    private View github() {
        LinearLayout b = new LinearLayout(a);
        b.setGravity(Gravity.CENTER_VERTICAL);
        b.setMinimumHeight(Estilo.dp(a, 48));
        b.setPadding(Estilo.dp(a, 14), 0, Estilo.dp(a, 18), 0);
        b.setBackground(Estilo.barra(a, 0xFF55555C, 0xFF26262B));
        ImageView logo = new ImageView(a);
        try (InputStream in = a.getAssets().open("github.png")) { logo.setImageBitmap(BitmapFactory.decodeStream(in)); } catch (IOException e) { /* queda el nombre */ }
        b.addView(logo, new LinearLayout.LayoutParams(Estilo.dp(a, 28), Estilo.dp(a, 28)));
        TextView name = Estilo.texto(a, "haveniiii", 18, Estilo.WHITE, true);
        name.setPadding(Estilo.dp(a, 10), 0, 0, 0);
        b.addView(name);
        b.setContentDescription("GitHub: haveniiii");
        return Estilo.tocable(a, b, v -> {
            try { a.startActivity(new Intent(Intent.ACTION_VIEW, Uri.parse(PERFIL))); } catch (ActivityNotFoundException e) { decir(PERFIL); }
        });
    }
}

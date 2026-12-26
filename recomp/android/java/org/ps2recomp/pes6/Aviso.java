package org.ps2recomp.pes6;

import android.app.Activity;
import android.content.ActivityNotFoundException;
import android.content.Context;
import android.content.Intent;
import android.graphics.BitmapFactory;
import android.graphics.Typeface;
import android.graphics.drawable.GradientDrawable;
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
import android.widget.ScrollView;
import android.widget.TextView;
import android.widget.Toast;

import java.io.IOException;
import java.io.InputStream;

/** Aviso al abrir una APK de prueba: estado, objetivo, enlace a GitHub y comentarios (docs/aviso.md). Solo si trae assets/github.png. */
final class Aviso {

    private static final String PERFIL = "https://github.com/haveniiii";
    private static final int MAX = 500;  // TEXT_MAX de server/registros.py
    private static final int GOLD = 0xFFF2B632, INK = 0xFF16181D, WHITE = 0xFFFFFFFF, SOFT = 0xFFC3C8D2;

    private final Activity a;
    private final Runnable play;
    private String draft = "";
    private boolean sending;

    private Aviso(Activity a, Runnable play) { this.a = a; this.play = play; }

    static void mostrar(Activity a, Runnable play) {
        try (InputStream in = a.getAssets().open("github.png")) { new Aviso(a, play).inicio(); } catch (IOException e) { play.run(); }
    }

    private int dp(float v) { return Math.round(v * a.getResources().getDisplayMetrics().density); }

    // ---------------------------------------------------------------- pantallas

    private void inicio() {
        LinearLayout box = pagina();
        box.addView(texto(Idioma.t("PES6 para Android", "PES6 for Android"), 26, WHITE, true));
        box.addView(texto(Idioma.t("VERSIÓN DE PRUEBA", "TEST VERSION"), 13, GOLD, true));
        box.addView(bloque(Idioma.t("Estado", "Status"), Idioma.t(
                "Ya se puede jugar: partidos, copas, ligas y online. Aún puede haber tirones, cierres o detalles visuales.",
                "It is playable: matches, cups, leagues and online. There may still be stutters, crashes or visual glitches.")));
        box.addView(bloque(Idioma.t("Objetivo", "Goal"), Idioma.t(
                "Saber cómo funciona en distintos teléfonos. Juega como siempre y cuéntanos qué falla.",
                "Learn how it runs on different phones. Play as usual and tell us what goes wrong.")));
        LinearLayout row = new LinearLayout(a);
        row.setGravity(Gravity.CENTER_VERTICAL);
        row.setPadding(0, dp(18), 0, 0);
        row.addView(boton(Idioma.t("JUGAR", "PLAY"), true, v -> play.run()));
        row.addView(boton(Idioma.t("Enviar comentario", "Send feedback"), false, v -> comentario()));
        row.addView(github());
        box.addView(row);
        if (Acceso.clave(a) != null)
            box.addView(pie(Idioma.t("Al abrir, consulta si esta versión de prueba sigue activa.", "On start, it checks whether this test version is still active.")));
        box.addView(pie(Idioma.HD_TEXT));
    }

    private void comentario() {
        LinearLayout box = pagina();
        box.addView(texto(Idioma.t("Enviar comentario", "Send feedback"), 22, WHITE, true));
        TextView note = texto(Idioma.t(
                "No escribas nombres, teléfonos, correos ni claves. Se envía con el modelo del teléfono y se borra a los 30 días.",
                "Do not include names, phone numbers, emails or passwords. It is sent with the phone model and deleted after 30 days."), 13, SOFT, false);
        note.setPadding(0, dp(4), 0, dp(10));
        box.addView(note);
        EditText edit = new EditText(a);
        edit.setInputType(InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_FLAG_MULTI_LINE | InputType.TYPE_TEXT_FLAG_CAP_SENTENCES);
        edit.setFilters(new InputFilter[] {new InputFilter.LengthFilter(MAX)});
        edit.setGravity(Gravity.TOP);
        edit.setMinLines(4);
        edit.setMaxLines(6);
        edit.setTextSize(16);
        edit.setTextColor(WHITE);
        edit.setHintTextColor(0xFF8A909C);
        edit.setHint(Idioma.t("¿Qué pasó y en qué parte del juego?", "What happened, and where in the game?"));
        edit.setBackground(fondo(0xFF23262E, 0xFF4A505C, 8));
        edit.setPadding(dp(12), dp(10), dp(12), dp(10));
        edit.setText(draft);
        edit.setSelection(draft.length());
        box.addView(edit, new LinearLayout.LayoutParams(LayoutParams.MATCH_PARENT, LayoutParams.WRAP_CONTENT));
        TextView count = texto(draft.length() + " / " + MAX, 12, SOFT, false);
        count.setGravity(Gravity.END);
        box.addView(count, new LinearLayout.LayoutParams(LayoutParams.MATCH_PARENT, LayoutParams.WRAP_CONTENT));
        edit.addTextChangedListener(new TextWatcher() {
            @Override public void beforeTextChanged(CharSequence s, int b, int c, int d) {}
            @Override public void onTextChanged(CharSequence s, int b, int c, int d) {}
            @Override public void afterTextChanged(Editable s) { draft = s.toString(); count.setText(s.length() + " / " + MAX); }
        });
        LinearLayout row = new LinearLayout(a);
        row.setPadding(0, dp(8), 0, 0);
        row.addView(boton(Idioma.t("ENVIAR", "SEND"), true, v -> enviar()));
        row.addView(boton(Idioma.t("Volver", "Back"), false, v -> inicio()));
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

    private LinearLayout pagina() {
        LinearLayout box = new LinearLayout(a);
        box.setOrientation(LinearLayout.VERTICAL);
        box.setPadding(dp(48), dp(20), dp(48), dp(20));
        LinearLayout center = new LinearLayout(a);
        center.setGravity(Gravity.CENTER);
        center.addView(box, new LinearLayout.LayoutParams(Math.min(dp(720), a.getResources().getDisplayMetrics().widthPixels), LayoutParams.WRAP_CONTENT));
        ScrollView scroll = new ScrollView(a);
        scroll.setFillViewport(true);
        scroll.setBackgroundColor(INK);
        scroll.addView(center);
        a.setContentView(scroll);
        return box;
    }

    private void decir(String s) { Toast.makeText(a, s, Toast.LENGTH_LONG).show(); }

    private TextView texto(String s, float size, int color, boolean bold) {
        TextView t = new TextView(a);
        t.setText(s);
        t.setTextSize(size);
        t.setTextColor(color);
        if (bold) t.setTypeface(Typeface.DEFAULT, Typeface.BOLD);
        return t;
    }

    private TextView pie(String s) {
        TextView t = texto(s, 11, 0xFF8A909C, false);
        t.setPadding(0, dp(10), 0, 0);
        return t;
    }

    private View bloque(String title, String body) {
        LinearLayout b = new LinearLayout(a);
        b.setOrientation(LinearLayout.VERTICAL);
        b.setPadding(0, dp(14), 0, 0);
        b.addView(texto(title, 14, GOLD, true));
        b.addView(texto(body, 16, WHITE, false));
        return b;
    }

    private static GradientDrawable fondo(int color, int border, int round) {
        GradientDrawable d = new GradientDrawable();
        d.setColor(color);
        d.setCornerRadius(round * 2f);
        d.setStroke(2, border);
        return d;
    }

    private View boton(String s, boolean main, View.OnClickListener click) {
        TextView t = texto(s, 16, main ? INK : WHITE, true);
        t.setGravity(Gravity.CENTER);
        t.setMinHeight(dp(48));
        t.setPadding(dp(22), 0, dp(22), 0);
        t.setBackground(fondo(main ? GOLD : 0xFF2C303A, main ? GOLD : 0xFF4A505C, dp(4)));
        return tocable(t, click);
    }

    private View tocable(View v, View.OnClickListener click) {
        v.setClickable(true);
        v.setFocusable(true);
        v.setOnClickListener(click);
        LinearLayout.LayoutParams p = new LinearLayout.LayoutParams(LayoutParams.WRAP_CONTENT, LayoutParams.WRAP_CONTENT);
        p.rightMargin = dp(12);
        v.setLayoutParams(p);
        return v;
    }

    private View github() {
        LinearLayout b = new LinearLayout(a);
        b.setGravity(Gravity.CENTER_VERTICAL);
        b.setMinimumHeight(dp(48));
        b.setPadding(dp(8), 0, dp(8), 0);
        ImageView logo = new ImageView(a);
        try (InputStream in = a.getAssets().open("github.png")) { logo.setImageBitmap(BitmapFactory.decodeStream(in)); } catch (IOException e) { /* queda el nombre */ }
        b.addView(logo, new LinearLayout.LayoutParams(dp(30), dp(30)));
        TextView name = texto("haveniiii", 16, WHITE, true);
        name.setPadding(dp(10), 0, 0, 0);
        b.addView(name);
        b.setContentDescription("GitHub: haveniiii");
        return tocable(b, v -> {
            try { a.startActivity(new Intent(Intent.ACTION_VIEW, Uri.parse(PERFIL))); } catch (ActivityNotFoundException e) { decir(PERFIL); }
        });
    }
}

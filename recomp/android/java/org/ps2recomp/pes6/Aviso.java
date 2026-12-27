package org.ps2recomp.pes6;

import android.app.Activity;
import android.content.Context;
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

/** Aviso al abrir una APK de prueba: estado, interruptor del mod, ajustes, comentarios y créditos (docs/aviso.md). Solo si trae assets/aviso.txt. */
final class Aviso {

    private static final int MAX = 500;  // TEXT_MAX de server/registros.py

    private final Activity a;
    private final Runnable play;
    private String draft = "";
    private boolean sending;

    private Aviso(Activity a, Runnable play) { this.a = a; this.play = play; }

    static void mostrar(Activity a, Runnable play) {
        try (InputStream in = a.getAssets().open("aviso.txt")) { new Aviso(a, play).inicio(); } catch (IOException e) { play.run(); }
    }

    // ---------------------------------------------------------------- pantallas

    private void inicio() {
        IsoActivity.atras(a, null);
        LinearLayout box = Estilo.pagina(a, Idioma.t("PES6 para Android", "PES6 for Android"), Dentro.hay(a.getPackageCodePath(), Dentro.ISO) ? "Personal" : Idioma.t("Versión de prueba", "Test version"), Acceso.clave(a) == null ? ""
                : Idioma.t("Al abrir, consulta si esta versión de prueba sigue activa.", "On start, it checks whether this test version is still active."));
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

    private void comentario() {
        IsoActivity.atras(a, this::inicio);
        LinearLayout box = Estilo.pagina(a, Idioma.t("Enviar comentario", "Send feedback"), "", Idioma.t(
                "Se envía con el modelo del teléfono y se borra a los 30 días.", "It is sent with the phone model and deleted after 30 days."));
        box.addView(Estilo.bloque(a, Idioma.t("Sin datos personales", "No personal data"), Idioma.t(
                "No escribas nombres, teléfonos, correos ni claves.", "Do not include names, phone numbers, emails or passwords.")));
        EditText edit = new EditText(a);
        edit.setInputType(InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_FLAG_MULTI_LINE | InputType.TYPE_TEXT_FLAG_CAP_SENTENCES);
        edit.setFilters(new InputFilter[] {new InputFilter.LengthFilter(MAX)});
        edit.setGravity(Gravity.TOP);
        edit.setMinLines(3);
        edit.setMaxLines(5);
        edit.setHintTextColor(0xFF6E6A66);
        edit.setHint(Idioma.t("¿Qué pasó y en qué parte del juego?", "What happened, and where in the game?"));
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
}

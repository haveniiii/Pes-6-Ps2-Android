package org.ps2recomp.pes6;

import android.app.Activity;
import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.Rect;
import android.graphics.RectF;
import android.os.Handler;
import android.os.Looper;
import android.text.InputFilter;
import android.text.InputType;
import android.view.Gravity;
import android.view.KeyEvent;
import android.view.View;
import android.view.WindowInsets;
import android.view.WindowManager;
import android.view.inputmethod.EditorInfo;
import android.view.inputmethod.InputMethodManager;
import android.widget.EditText;
import android.widget.FrameLayout;
import android.widget.TextView;

import java.nio.charset.StandardCharsets;
import java.util.Arrays;

/**
 * El final del partido online: revancha de a dos, detalles, y el chat con el teclado del teléfono. Lo que se muestra viene de pes6_online_final.h.
 * El chat vive en memoria mientras dure el partido: ni aquí ni en el nativo se guarda ni se registra.
 */
final class FinalPartido extends FrameLayout {

    /** pes6_online_final.h, describe; vacío = no es el final. */
    private static native byte[] nativeShown();
    private static native void nativeTap(int what, int row, byte[] text);
    /** El ping y luego "1|0<tab>texto" por línea. */
    private static native byte[] nativeChat();
    private static native boolean nativeSay(byte[] text);

    private static final int ROW = 1, BACK = 4, WRITE = 100, SEND = 101;  // desde 100 son de esta pantalla
    private static final int MAX = 80;  // letras; el nativo corta en 160 bytes
    private static final float SIDE = 56, LEFT_W = 258, GAP = 30, BOX_TOP = 352, BOX_H = 26;

    private final Handler handler = new Handler(Looper.getMainLooper());
    private final Activity activity;
    private final Tablero board;
    private final EditText edit;
    private final TextView send;
    private byte[] raw = {}, said = {};
    private String[] l = {};
    private String ping = "0";
    private String[][] chat = {};
    private int keyboard;      // lo que tapa el teclado, en píxeles
    private boolean writing;

    private final Runnable poll = new Runnable() {
        @Override public void run() {
            try {
                update(nativeShown());
                if (getVisibility() == VISIBLE) chat(nativeChat());
            } catch (UnsatisfiedLinkError e) { /* la biblioteca aún no carga */ }
            handler.postDelayed(this, getVisibility() == VISIBLE ? 33 : 100);
        }
    };

    FinalPartido(Activity a) {
        super(a);
        activity = a;
        board = new Tablero(a);
        addView(board, new LayoutParams(LayoutParams.MATCH_PARENT, LayoutParams.MATCH_PARENT));

        edit = new EditText(a) {
            @Override public boolean onKeyPreIme(int key, KeyEvent e) {  // "atrás" cierra el teclado y también la escritura
                if (key == KeyEvent.KEYCODE_BACK && writing) {
                    if (e.getAction() == KeyEvent.ACTION_UP) write(false);
                    return true;
                }
                return super.onKeyPreIme(key, e);
            }
        };
        edit.setSingleLine(true);
        edit.setInputType(InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_FLAG_CAP_SENTENCES | InputType.TYPE_TEXT_FLAG_AUTO_CORRECT);
        // Sin el editor a pantalla completa, y sin que el teclado aprenda de lo que se escribe aquí.
        edit.setImeOptions(EditorInfo.IME_ACTION_SEND | EditorInfo.IME_FLAG_NO_EXTRACT_UI | EditorInfo.IME_FLAG_NO_FULLSCREEN | EditorInfo.IME_FLAG_NO_PERSONALIZED_LEARNING);
        edit.setFilters(new InputFilter[] {new InputFilter.LengthFilter(MAX)});
        edit.setImportantForAutofill(View.IMPORTANT_FOR_AUTOFILL_NO);
        edit.setSaveEnabled(false);
        edit.setHint(Idioma.t("Escribe un mensaje", "Write a message"));
        edit.setHintTextColor(0xFF6B7476);
        edit.setTextColor(0xFF1A1A1A);
        edit.setBackground(Estilo.barra(a, 0xFFFFFFFF, 0xFFF0F1EF));
        edit.setOnEditorActionListener((v, action, e) -> {
            if (action == EditorInfo.IME_ACTION_SEND || (e != null && e.getKeyCode() == KeyEvent.KEYCODE_ENTER && e.getAction() == KeyEvent.ACTION_DOWN)) say();
            return true;  // el teclado queda abierto para seguir
        });
        addView(edit, new LayoutParams(1, 1));
        send = Estilo.texto(a, Idioma.t("Enviar", "Send"), 20, 0xFF1A1A1A, false);
        send.setGravity(Gravity.CENTER);
        send.setBackground(Estilo.tecla(a, true));
        send.setOnClickListener(v -> say());
        addView(send, new LayoutParams(1, 1));
        edit.setVisibility(GONE);
        send.setVisibility(GONE);

        // Desde Android 11 el sistema dice cuánto mide el teclado; antes se deduce de lo que queda a la vista.
        if (android.os.Build.VERSION.SDK_INT >= 30) setOnApplyWindowInsetsListener((v, in) -> {
            boolean open = in.isVisible(WindowInsets.Type.ime());
            covered(open ? in.getInsets(WindowInsets.Type.ime()).bottom : 0);
            return in;
        });
        else getViewTreeObserver().addOnGlobalLayoutListener(() -> {
            Rect seen = new Rect();
            getWindowVisibleDisplayFrame(seen);
            int hidden = getRootView().getHeight() - seen.bottom;
            covered(hidden > getRootView().getHeight() / 5 ? hidden : 0);
        });
        setVisibility(GONE);
    }

    @Override protected void onAttachedToWindow() { super.onAttachedToWindow(); handler.post(poll); }

    @Override protected void onDetachedFromWindow() { handler.removeCallbacks(poll); super.onDetachedFromWindow(); }

    // ------------------------------------------------------------------ datos

    private void update(byte[] now) {
        if (now == null || Arrays.equals(now, raw)) return;
        raw = now;
        l = new String(now, StandardCharsets.UTF_8).split("\n", -1);
        final boolean open = now.length > 0 && l.length > 12;
        if (!open && writing) write(false);
        if (open && getVisibility() != VISIBLE) edit.setText("");  // un final nuevo
        setVisibility(open ? VISIBLE : GONE);
        if (open) {
            if (writing && gone()) write(false);
            board.setContentDescription(l[1] + ". " + l[4] + " " + l[5] + " " + l[6] + ". " + l[2]);
        }
        board.invalidate();
    }

    private void chat(byte[] now) {
        if (now == null || Arrays.equals(now, said)) return;
        said = now;
        String[] all = new String(now, StandardCharsets.UTF_8).split("\n", -1);
        ping = all[0];
        chat = new String[all.length - 1][];
        for (int i = 1; i < all.length; i++) chat[i - 1] = all[i].split("\t", 2);
        board.invalidate();
    }

    private boolean gone() { return l[9].endsWith("\t2"); }

    /** El "atrás" de Android, botón o gesto: cierra la escritura o los detalles. En el menú no hace nada, para no salir sin querer. */
    boolean atras() {
        if (getVisibility() != VISIBLE) return false;
        if (writing) write(false);
        else if (l[0].equals("1")) nativeTap(BACK, 0, new byte[0]);
        return true;
    }

    // ------------------------------------------------------------------ escribir

    private void write(boolean on) {
        if (writing == on) return;
        writing = on;
        InputMethodManager keys = (InputMethodManager) activity.getSystemService(Context.INPUT_METHOD_SERVICE);
        edit.setVisibility(on ? VISIBLE : GONE);
        send.setVisibility(on ? VISIBLE : GONE);
        if (on) {
            keyboard = 0;
            place();
            // El juego no cambia de tamaño: solo sube el cuadro. Antes de Android 11, sin RESIZE no se sabría cuánto tapa el teclado.
            activity.getWindow().setSoftInputMode(android.os.Build.VERSION.SDK_INT >= 30 ? WindowManager.LayoutParams.SOFT_INPUT_ADJUST_NOTHING : WindowManager.LayoutParams.SOFT_INPUT_ADJUST_RESIZE);
            edit.requestFocus();
            edit.post(() -> keys.showSoftInput(edit, InputMethodManager.SHOW_IMPLICIT));
        } else {
            keys.hideSoftInputFromWindow(getWindowToken(), 0);
            edit.clearFocus();
            View game = org.libsdl.app.SDLActivity.getContentView();  // que el mando vuelva a llegarle al juego
            if (game instanceof android.view.ViewGroup && ((android.view.ViewGroup) game).getChildCount() > 0) ((android.view.ViewGroup) game).getChildAt(0).requestFocus();
        }
        board.invalidate();
    }

    private void covered(int pixels) {
        if (!writing || pixels == keyboard) return;
        final boolean closed = keyboard > 0 && pixels == 0;  // se cerró con el botón del propio teclado
        keyboard = pixels;
        if (closed) write(false);
        else place();
    }

    /** Escribiendo, el cuadro va pegado al teclado y ocupa casi todo el ancho. */
    private void place() {
        final float k = Math.max(1, board.getHeight()) / Tactil.H;
        final int tall = Math.round(38 * k), side = Math.round(40 * k), button = Math.round(110 * k), gap = Math.round(8 * k);
        LayoutParams e = new LayoutParams(Math.max(1, getWidth() - 2 * side - button - gap), tall, Gravity.BOTTOM | Gravity.LEFT);
        e.setMargins(side, 0, 0, keyboard + gap);
        edit.setLayoutParams(e);
        edit.setTypeface(Estilo.fuente(activity));
        edit.setTextSize(android.util.TypedValue.COMPLEX_UNIT_PX, 18 * k);
        edit.setPadding(Math.round(10 * k), 0, Math.round(10 * k), 0);
        LayoutParams s = new LayoutParams(button, tall, Gravity.BOTTOM | Gravity.RIGHT);
        s.setMargins(0, 0, side, keyboard + gap);
        send.setLayoutParams(s);
        send.setTextSize(android.util.TypedValue.COMPLEX_UNIT_PX, 18 * k);
        board.invalidate();
    }

    private void say() {
        String text = edit.getText().toString().trim();
        if (text.isEmpty() || gone()) return;
        if (nativeSay(text.getBytes(StandardCharsets.UTF_8))) edit.setText("");  // si la cola está llena, el texto queda para reintentar
    }

    // ------------------------------------------------------------------ dibujo

    private final class Tablero extends Tactil {

        Tablero(Activity a) { super(a); }

        @Override
        protected void tocado(Spot s) {
            if (writing) { write(false); return; }  // tocar fuera del cuadro lo cierra
            if (s.what == WRITE) write(true);
            else if (s.what != SEND) nativeTap(s.what, s.row, s.text.getBytes(StandardCharsets.UTF_8));
        }

        @Override
        protected void onDraw(Canvas c) {
            if (l.length < 13) return;
            final float w = pagina(c, l[1], l[2]), left = Math.max(SIDE, (w - 760) / 2), right = w - left;
            if (l[0].equals("1")) details(c, left + 40, right - 40);
            else menu(c, left, right);
            if (writing) typing(c, w);
        }

        private void menu(Canvas c, float left, float right) {
            marco(c, left, 48, right, 112, l[7].isEmpty() ? Idioma.t("Final del partido", "Full time") : l[7]);
            float mid = (left + right) / 2, half = mid - left - 60;
            text(c, l[4], left + half / 2 + 8, 100, 22, 0xFF1A1A1A, Paint.Align.CENTER, half);
            text(c, l[5], mid, 102, 27, 0xFF1A1A1A, Paint.Align.CENTER, 110);
            text(c, l[6], right - half / 2 - 8, 100, 22, 0xFF1A1A1A, Paint.Align.CENTER, half);

            final int n = Integer.parseInt(l[11]), cursor = Integer.parseInt(l[3]);
            for (int i = 0; i < n; i++) {
                String[] row = l[12 + i].split("\t", 3);
                boolean off = row[2].equals("1");
                RectF r = new RectF(left, 134 + i * 50, left + LEFT_W, 134 + i * 50 + 38);
                boolean held = !off && pressed(add(r.left, r.top, r.right, r.bottom, ROW, i, row[0]));
                pill(c, r, tocando() ? held : i == cursor && !off, off);
                float room = LEFT_W - 24;
                if (!row[1].isEmpty()) room -= marca(c, row[1], r, l[9].endsWith("\t1") && !row[1].startsWith("1") ? 0xFF1F7A3A : 0xFF22334D, 120);
                text(c, row[0], r.left + 12, r.centerY() + 6, 17.5f, off ? 0xFF6E7775 : 0xFF1A1A1A, Paint.Align.LEFT, room);
            }

            final float x = left + LEFT_W + GAP;
            marco(c, x, 134, right, 134 + 26 + 78, Idioma.t("Jugadores", "Players"));
            for (int i = 0; i < 2; i++) player(c, l[8 + i].split("\t", 3), i, x, 160 + i * 26, right);
            franja(c, 2, x, 212, right, 26);
            text(c, Idioma.t("Serie de hoy", "Today's series"), x + 11, 231, 16, 0xFF1A1A1A, Paint.Align.LEFT, 130);
            text(c, l[10], right - 11, 231, 16, 0xFF1A1A1A, Paint.Align.RIGHT, right - x - 160);

            marco(c, x, 248, right, 248 + 26 + 75, "Chat");
            lines(c, 3, x, 274, right, 25);
            RectF box = new RectF(x - 2, BOX_TOP, right - 92, BOX_TOP + BOX_H), go = new RectF(right - 84, BOX_TOP, right + 2, BOX_TOP + BOX_H);
            fill(c, box.left, box.top, box.right, box.bottom, 0xFF3C5679, 0xFF3C5679, false);
            fill(c, box.left + 2, box.top + 2, box.right - 2, box.bottom - 2, gone() ? 0xFFB4B6B6 : 0xFFFFFFFF, gone() ? 0xFFB4B6B6 : 0xFFFFFFFF, false);
            text(c, gone() ? l[9].substring(0, l[9].indexOf('\t')) + Idioma.t(" ya no está", " is gone") : Idioma.t("Toca para escribir...", "Tap to write..."), box.left + 9, box.centerY() + 5, 15, 0xFF6B7476, Paint.Align.LEFT, box.right - box.left - 18);
            pill(c, go, false, gone());
            text(c, Idioma.t("Enviar", "Send"), go.centerX(), go.centerY() + 5.5f, 16, gone() ? 0xFF6E7775 : 0xFF1A1A1A, Paint.Align.CENTER, 80);
            if (!gone()) add(box.left, 248, go.right, 381, WRITE, 0, "");  // todo el chat abre el teclado: el cuadro solo es bajo para el dedo
        }

        private void player(Canvas c, String[] who, int i, float x, float y, float right) {
            franja(c, i, x, y, right, 26);
            text(c, who[0], x + 11, y + 19, 17, 0xFF1A1A1A, Paint.Align.LEFT, 150);
            if (i == 1 && !ping.equals("0") && !who[2].equals("2")) {
                float w = Math.min(p.measureText(who[0]), 150);
                text(c, ping + " ms", x + 11 + w + 9, y + 19, 13.5f, 0xFF4C5557, Paint.Align.LEFT, 60);
            }
            text(c, who[1], right - 11, y + 19, 17, who[2].equals("1") ? 0xFF0F6A2C : who[2].equals("2") ? 0xFF982019 : 0xFF4C5557, Paint.Align.RIGHT, right - x - 250);
        }

        /** Los últimos mensajes que caben. */
        private void lines(Canvas c, int rows, float x, float y, float right, float step) {
            final int from = Math.max(0, chat.length - rows);
            for (int i = 0; i < rows; i++) {
                franja(c, i, x, y + i * step, right, step);
                if (from + i >= chat.length) continue;
                String[] m = chat[from + i];
                boolean mine = m[0].equals("1");
                String who = l[mine ? 8 : 9];
                text(c, who.substring(0, who.indexOf('\t')), x + 11, y + i * step + 18, 15, mine ? 0xFF7A5A00 : 0xFF0F4F86, Paint.Align.LEFT, 78);
                text(c, m.length > 1 ? m[1] : "", x + 96, y + i * step + 18, 15, 0xFF1A1A1A, Paint.Align.LEFT, right - x - 106);
            }
        }

        private void details(Canvas c, float left, float right) {
            backButton(c, left, BACK);
            final int at = 13 + Integer.parseInt(l[11]), n = Integer.parseInt(l[at - 1]);
            final float step = 37;
            marco(c, left, 50, right, 76 + n * step, l[4] + "  " + l[5] + "  " + l[6]);
            for (int i = 0; i < n; i++) {
                String[] d = l[at + i].split("\t", 3);
                float y = 76 + i * step;
                franja(c, i, left, y, right, step);
                text(c, d[1], left + 80, y + 25, 19, 0xFF1A1A1A, Paint.Align.CENTER, 120);
                text(c, d[0], (left + right) / 2, y + 25, 19, 0xFF1A1A1A, Paint.Align.CENTER, 260);
                text(c, d[2], right - 80, y + 25, 19, 0xFF1A1A1A, Paint.Align.CENTER, 120);
            }
        }

        /** Con el teclado abierto: lo de atrás oscurecido y los últimos mensajes sobre el cuadro, los que entren. */
        private void typing(Canvas c, float w) {
            soloFondo();
            final float base = H - keyboard * H / getHeight() - 54, step = 25;
            fill(c, 0, 0, w, H, 0xA0000000, 0xA0000000, false);
            final int rows = Math.max(1, Math.min(5, (int) ((base - 34) / step)));
            final float top = Math.max(4, base - rows * step - 26);
            flecha(c, 40, top, BACK);
            marco(c, 112, top, w - 40, base, "Chat");
            lines(c, rows, 112, base - rows * step, w - 40, step);
            add(0, 0, w, H, WRITE, 1, "");  // tocar fuera cierra
        }
    }
}

package org.ps2recomp.pes6;

import android.app.Activity;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.Path;
import android.graphics.RectF;
import android.os.Handler;
import android.os.Looper;
import android.view.View;

import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.List;

/**
 * El menú online para tocar: opciones a la izquierda y estadísticas fijas a la derecha, con el estilo de los menús del juego. Tapa el menú que
 * el juego sigue manejando debajo (pes6_online.cpp): de ahí viene lo que se muestra, y ahí va lo que se toca. El mando le llega al juego
 * como siempre, y aquí solo se ve moverse el cursor. Medidas en 448 líneas, como las de la PS2.
 */
final class Multijugador extends Tactil {

    /** pes6_online_touch.h, describe: una línea por dato; vacío = el menú está cerrado. */
    private static native byte[] nativeShown();
    /** 1 fila, 2 letra, 3 confirmar, 4 volver, 5 correr la lista `row` filas. */
    private static native void nativeTap(int what, int row, byte[] text);

    private static final int ROW = 1, TYPE = 2, OK = 3, BACK = 4, SCROLL = 5;
    private static final int LIST = 0, CODE = 1;
    private static final String[] KEYS = {"1234567890", "QWERTYUIOP", "ASDFGHJKL", "ZXCVBNM"};
    private static final String NOT_IN_CODES = "01ILO";  // se confunden entre sí: los códigos nunca las llevan (LETTERS de salas.py)
    private static final float LEFT_W = 270, PANEL_W = 330, GAP = 24;

    private final Handler handler = new Handler(Looper.getMainLooper());
    private byte[] raw = {};
    private float rowStep = 36;

    private int kind, cursor, above, below;
    private String title = "", help = "", owner = "", last = "";
    private String[] rows = {};
    private final List<String[]> stats = new ArrayList<>();

    private final Runnable poll = new Runnable() {
        @Override public void run() {
            try { update(nativeShown()); } catch (UnsatisfiedLinkError e) { /* la biblioteca aún no carga */ }
            handler.postDelayed(this, getVisibility() == VISIBLE ? 33 : 100);
        }
    };

    Multijugador(Activity a) {
        super(a);
        setVisibility(GONE);
    }

    @Override protected void onAttachedToWindow() { super.onAttachedToWindow(); handler.post(poll); }

    @Override protected void onDetachedFromWindow() { handler.removeCallbacks(poll); super.onDetachedFromWindow(); }

    void update(byte[] now) {
        if (now == null || Arrays.equals(now, raw)) return;
        raw = now;
        if (now.length == 0 || !read(new String(now, StandardCharsets.UTF_8).split("\n", -1))) {
            soltar();
            setVisibility(GONE);
            return;
        }
        setContentDescription(title + ". " + String.join(". ", rows) + ". " + help);
        setVisibility(VISIBLE);
        invalidate();
    }

    private boolean read(String[] l) {
        try {
            kind = Integer.parseInt(l[0]);
            title = l[1];
            help = l[2];
            cursor = Integer.parseInt(l[3]);
            above = Integer.parseInt(l[4]);
            below = Integer.parseInt(l[5]);
            int n = Integer.parseInt(l[6]), at = 7 + n;
            rows = Arrays.copyOfRange(l, 7, at);
            owner = l[at++];
            stats.clear();
            while (at < l.length - 1) stats.add(l[at++].split("\t", 2));
            last = l[at];
            return true;
        } catch (RuntimeException e) {  // una descripción que no se entiende: queda el menú del juego
            android.util.Log.w("Pes6Online", "menú", e);
            return false;
        }
    }

    // ------------------------------------------------------------------ dibujo

    @Override
    protected void onDraw(Canvas c) {
        final float w = pagina(c, title, help), left = (w - LEFT_W - GAP - PANEL_W) / 2;
        backButton(c, left, BACK);
        if (kind == LIST) list(c, left); else keys(c, left);
        if (kind == LIST) panel(c, left + LEFT_W + GAP);
    }

    private void list(Canvas c, float left) {
        final int n = rows.length;
        final float step = Math.min(46, 322f / Math.max(1, n)), tall = Math.min(36, step - 4);
        rowStep = step;
        if (above > 0) more(c, left - 22, 104, -1);
        if (below > 0) more(c, left - 22, 360, 1);
        for (int i = 0; i < n; i++) {
            float y = 50 + i * step;
            Spot s = add(left, y, left + LEFT_W, y + tall, ROW, i, rows[i]);
            boolean on = tocando() ? pressed(s) : i == cursor;
            pill(c, s.at, on, false);
            int cut = rows[i].indexOf("   ");  // "Sala 1   5/16": lo de la derecha va aparte
            float room = LEFT_W - 24;
            if (cut > 0) {
                room -= marca(c, rows[i].substring(cut).trim(), s.at, 0xFF22334D, LEFT_W / 2);
            }
            text(c, cut > 0 ? rows[i].substring(0, cut) : rows[i], left + 12, s.at.centerY() + 6, 17.5f, 0xFF1A1A1A, Paint.Align.LEFT, room);
        }
    }

    /** Flecha: hay más filas hacia ese lado; se arrastra la lista. */
    private void more(Canvas c, float x, float y, int way) {
        Path a = new Path();
        a.moveTo(x - 10, y - 5 * way);
        a.lineTo(x + 10, y - 5 * way);
        a.lineTo(x, y + 7 * way);
        a.lineTo(x - 10, y - 5 * way);
        p.setColor(0xFFFFFFFF);
        c.drawPath(a, p);
    }

    /** El código o el nombre: las casillas arriba y un teclado propio, sin el del teléfono, que taparía la mitad. */
    private void keys(Canvas c, float left) {
        final float wide = LEFT_W + GAP + PANEL_W;
        String spelled = rows.length > 0 ? rows[0] : "";
        final int n = spelled.length() / 3;  // cada letra ocupa tres lugares: " A " o "[A]" donde va el cursor
        final float cell = Math.min(46, wide / Math.max(1, n)), x0 = left + (wide - n * cell) / 2;
        for (int i = 0; i < n; i++) {
            boolean here = spelled.charAt(i * 3) == '[';
            RectF r = new RectF(x0 + i * cell + 2, 50, x0 + (i + 1) * cell - 2, 94);
            pill(c, r, here, false);
            char ch = spelled.charAt(i * 3 + 1);
            if (ch != '_') text(c, String.valueOf(ch), r.centerX(), r.centerY() + 8.5f, 25, 0xFF1A1A1A, Paint.Align.CENTER, cell);
        }
        final float kw = wide / 10;
        for (int i = 0; i < KEYS.length; i++) {
            final boolean space = kind != CODE && i == KEYS.length - 1;
            final float y = 106 + i * 54, from = left + (wide - (KEYS[i].length() + (space ? 3 : 0)) * kw) / 2;
            for (int j = 0; j < KEYS[i].length(); j++) {
                String letter = KEYS[i].substring(j, j + 1);
                RectF r = new RectF(from + j * kw + 2, y, from + (j + 1) * kw - 2, y + 48);
                boolean off = kind == CODE && NOT_IN_CODES.contains(letter);
                pill(c, r, !off && pressed(add(r.left, r.top, r.right, r.bottom, TYPE, 0, letter)), off);
                text(c, letter, r.centerX(), r.centerY() + 7.5f, 22, off ? 0xFF7B8583 : 0xFF1A1A1A, Paint.Align.CENTER, kw);
            }
            if (!space) continue;
            float x = from + KEYS[i].length() * kw;
            Spot s = add(x + 2, y, x + 3 * kw - 2, y + 48, TYPE, 0, " ");
            pill(c, s.at, pressed(s), false);
            text(c, Idioma.t("Espacio", "Space"), s.at.centerX(), s.at.centerY() + 6.5f, 18, 0xFF1A1A1A, Paint.Align.CENTER, 3 * kw);
        }
        Spot erase = add(left, 326, left + wide / 2 - 6, 370, TYPE, 0, "\b"), ok = add(left + wide / 2 + 6, 326, left + wide, 370, OK, 0, "");
        pill(c, erase.at, pressed(erase), false);
        pill(c, ok.at, true, false);
        text(c, Idioma.t("Borrar", "Delete"), erase.at.centerX(), erase.at.centerY() + 7, 20, 0xFF1A1A1A, Paint.Align.CENTER, wide / 2);
        text(c, kind == CODE ? Idioma.t("Entrar", "Join") : Idioma.t("Guardar", "Save"), ok.at.centerX(), ok.at.centerY() + 7, 20, 0xFF1A1A1A, Paint.Align.CENTER, wide / 2);
    }

    private void panel(Canvas c, float x) {
        final float top = 50, head = 26, step = 30, r = x + PANEL_W, bottom = top + head + step * (stats.size() + 1);
        marco(c, x, top, r, bottom, owner);
        float y = top + head;
        for (int i = 0; i <= stats.size(); i++, y += step) {
            franja(c, i, x, y, r, step);
            String[] s = i < stats.size() ? stats.get(i) : new String[] {Idioma.t("Últimos 5", "Last 5"), last.isEmpty() ? "-" : null};
            text(c, s[0], x + 11, y + 20.5f, 17, 0xFF1A1A1A, Paint.Align.LEFT, PANEL_W * .6f);
            if (s.length > 1 && s[1] != null) text(c, s[1], r - 11, y + 20.5f, 17, 0xFF1A1A1A, Paint.Align.RIGHT, PANEL_W * .4f);
        }
        y -= step;
        for (int i = 0; i < last.length(); i++) {
            char ch = last.charAt(i);
            RectF box = new RectF(r - 11 - 26 * (last.length() - i) + 4, y + 4.5f, r - 11 - 26 * (last.length() - i) + 26, y + 26.5f);
            p.setColor(ch == 'G' ? 0xFF1F7A3A : ch == 'P' ? 0xFFA3302A : 0xFF7A7A7A);
            c.drawRoundRect(box, 3, 3, p);
            text(c, ch == 'G' ? Idioma.t("G", "W") : ch == 'P' ? Idioma.t("P", "L") : Idioma.t("E", "D"), box.centerX(), box.centerY() + 5, 14.5f, 0xFFFFFFFF, Paint.Align.CENTER, 22);
        }
    }

    @Override
    protected void tocado(Spot s) { nativeTap(s.what, s.row, s.text.getBytes(StandardCharsets.UTF_8)); }

    @Override
    protected boolean arrastrar(float rows) {
        int n = (int) (rows * 36 / rowStep);
        if (kind != LIST || above + below == 0 || n == 0) return false;
        nativeTap(SCROLL, n, new byte[0]);
        return true;
    }
}

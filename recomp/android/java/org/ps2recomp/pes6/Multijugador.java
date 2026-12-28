package org.ps2recomp.pes6;

import android.app.Activity;
import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.LinearGradient;
import android.graphics.Paint;
import android.graphics.Path;
import android.graphics.Rect;
import android.graphics.RectF;
import android.graphics.Shader;
import android.os.Handler;
import android.os.Looper;
import android.view.MotionEvent;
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
final class Multijugador extends View {

    /** pes6_online_touch.h, describe: una línea por dato; vacío = el menú está cerrado. */
    private static native byte[] nativeShown();
    /** 1 fila, 2 letra, 3 confirmar, 4 volver, 5 correr la lista `row` filas. */
    private static native void nativeTap(int what, int row, byte[] text);

    private static final int ROW = 1, TYPE = 2, OK = 3, BACK = 4, SCROLL = 5;
    private static final int LIST = 0, CODE = 1;
    private static final String[] KEYS = {"1234567890", "QWERTYUIOP", "ASDFGHJKL", "ZXCVBNM"};
    private static final String NOT_IN_CODES = "01ILO";  // se confunden entre sí: los códigos nunca las llevan (LETTERS de salas.py)
    private static final float H = 448, LEFT_W = 270, PANEL_W = 330, GAP = 24, BAR = 36, HELP = 383, FOOT = 407;

    /** Algo que se puede tocar. */
    private static final class Spot {
        final RectF at;
        final int what, row;
        final String text;
        Spot(float l, float t, float r, float b, int what, int row, String text) { at = new RectF(l, t, r, b); this.what = what; this.row = row; this.text = text; }
        boolean same(Spot o) { return o != null && what == o.what && row == o.row && name().equals(o.name()); }
        private String name() { int cut = text.indexOf("   "); return cut < 0 ? text : text.substring(0, cut); }  // el ping cambia mientras se toca
    }

    private final Paint p = new Paint(Paint.ANTI_ALIAS_FLAG | Paint.FILTER_BITMAP_FLAG);
    private final Handler handler = new Handler(Looper.getMainLooper());
    private final List<Spot> spots = new ArrayList<>();
    private Bitmap back;
    private byte[] raw = {};
    private Spot down;
    private boolean inside;
    private float dragY;     // desde dónde se cuenta la fila siguiente al arrastrar
    private boolean dragged;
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
        p.setTypeface(Estilo.fuente(a));
        setVisibility(GONE);
    }

    @Override protected void onAttachedToWindow() { super.onAttachedToWindow(); handler.post(poll); }

    @Override protected void onDetachedFromWindow() { handler.removeCallbacks(poll); super.onDetachedFromWindow(); }

    @Override protected void onSizeChanged(int w, int h, int oldW, int oldH) { back = w > 0 && h > 0 ? Fondo.de(w, h) : null; }

    void update(byte[] now) {
        if (now == null || Arrays.equals(now, raw)) return;
        raw = now;
        if (now.length == 0 || !read(new String(now, StandardCharsets.UTF_8).split("\n", -1))) {
            down = null;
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
        final float k = getHeight() / H, w = getWidth() / k, left = (w - LEFT_W - GAP - PANEL_W) / 2;
        c.scale(k, k);
        spots.clear();
        p.setShader(null);
        p.setColor(0xFF000000);
        c.drawRect(0, 0, w, H, p);
        if (back != null) c.drawBitmap(back, null, new RectF(0, BAR, w, HELP), p);
        fill(c, 0, 0, w, BAR, 0xFF323332, 0xFF323332, false);
        fill(c, 0, BAR, w, BAR + 1.5f, 0xFFE5AF50, 0xFFE5AF50, false);
        outlined(c, title, 40, 25.5f, 21);
        fill(c, 0, HELP, w, FOOT, 0xFFC2C2C2, 0xFFA9A9A9, false);
        fill(c, 0, HELP - 2, w, HELP, 0xFF000000, 0xFF000000, false);
        text(c, help, 40, 401, 16.5f, 0xFF1A1A1A, Paint.Align.LEFT, w - 80);

        backButton(c, left);
        if (kind == LIST) list(c, left); else keys(c, left);
        if (kind == LIST) panel(c, left + LEFT_W + GAP);
    }

    private void backButton(Canvas c, float left) {
        Spot s = add(Math.max(8, left - 76), 50, Math.max(8, left - 76) + 60, 86, BACK, 0, "");
        pill(c, s.at, pressed(s), false);
        p.setStyle(Paint.Style.STROKE);
        p.setStrokeWidth(3.5f);
        p.setStrokeCap(Paint.Cap.ROUND);
        Path arrow = new Path();
        float x = s.at.centerX(), y = s.at.centerY();
        arrow.moveTo(x + 9, y);
        arrow.lineTo(x - 9, y);
        arrow.moveTo(x - 2, y - 7);
        arrow.lineTo(x - 9, y);
        arrow.lineTo(x - 2, y + 7);
        c.drawPath(arrow, p);
        p.setStyle(Paint.Style.FILL);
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
            boolean on = down != null ? pressed(s) : i == cursor;
            pill(c, s.at, on, false);
            int cut = rows[i].indexOf("   ");  // "Sala 1   5/16": lo de la derecha va aparte
            float room = LEFT_W - 24;
            if (cut > 0) {
                String side = rows[i].substring(cut).trim();
                size(15);
                float sw = p.measureText(side) + 16;
                p.setColor(0xFF22334D);
                c.drawRoundRect(new RectF(s.at.right - 8 - sw, s.at.centerY() - 10.5f, s.at.right - 8, s.at.centerY() + 10.5f), 10.5f, 10.5f, p);
                text(c, side, s.at.right - 8 - sw / 2, s.at.centerY() + 5, 15, 0xFFFFFFFF, Paint.Align.CENTER, sw);
                room -= sw + 8;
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
        fill(c, x - 2, top - 2, r + 2, bottom + 2, 0xFF3C5679, 0xFF3C5679, true);
        fill(c, x, top, r, bottom, 0xFFB4B6B6, 0xFFB4B6B6, false);
        p.setShader(new LinearGradient(x, 0, r, 0, new int[] {0xFF22334D, 0xFF4B6A98, 0xFF22334D}, null, Shader.TileMode.CLAMP));
        c.drawRect(x, top, r, top + head, p);
        p.setShader(null);
        text(c, owner, x + PANEL_W / 2, top + 19, 17, 0xFFFFFFFF, Paint.Align.CENTER, PANEL_W - 20);
        float y = top + head;
        for (int i = 0; i <= stats.size(); i++, y += step) {
            if (i % 2 == 1) fill(c, x, y, r, y + step, 0xFFC4C8C6, 0xFFC4C8C6, false);
            fill(c, x, y, r, y + 1, 0xFF8B9294, 0xFF8B9294, false);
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

    // ------------------------------------------------------------------ piezas

    private Spot add(float l, float t, float r, float b, int what, int row, String text) {
        Spot s = new Spot(l, t, r, b, what, row, text);
        spots.add(s);
        return s;
    }

    private boolean pressed(Spot s) { return inside && s.same(down); }

    /** Botón de lista del juego: gris verdoso, amarillo si es el elegido, o apagado si no se puede tocar. */
    private void pill(Canvas c, RectF r, boolean on, boolean off) {
        p.setColor(0x50000000);
        c.drawRoundRect(new RectF(r.left + 2, r.top + 2.5f, r.right + 2, r.bottom + 2.5f), 4, 4, p);
        if (on) {
            p.setColor(0xFFECE6C9);
            c.drawRoundRect(new RectF(r.left - 2, r.top - 2, r.right + 2, r.bottom + 2), 5, 5, p);
        }
        p.setColor(on ? 0xFF6D5C14 : 0xFF39444A);
        c.drawRoundRect(r, 4, 4, p);
        p.setShader(new LinearGradient(r.left, 0, r.right, 0, on ? 0xFFD0B132 : off ? 0xFF9BA3A0 : 0xFFD2DAD3, on ? 0xFFD0B132 : off ? 0xFF8B9491 : 0xFF9FB0AE, Shader.TileMode.CLAMP));
        p.setAlpha(255);
        c.drawRoundRect(new RectF(r.left + 1.2f, r.top + 1.2f, r.right - 1.2f, r.bottom - 1.2f), 3, 3, p);
        p.setShader(null);
        p.setColor(0xFF1A1A1A);
    }

    private void fill(Canvas c, float l, float t, float r, float b, int top, int bottom, boolean edge) {
        p.setShader(top == bottom ? null : new LinearGradient(0, t, 0, b, top, bottom, Shader.TileMode.CLAMP));
        p.setColor(edge ? 0xFF000000 : top);
        if (edge) { c.drawRect(l - 1, t - 1, r + 1, b + 1, p); p.setColor(top); }
        c.drawRect(l, t, r, b, p);
        p.setShader(null);
    }

    private void size(float s) { p.setTextSize(s); p.setTextScaleX(1); }

    private void text(Canvas c, String s, float x, float y, float size, int color, Paint.Align align, float max) {
        size(size);
        float w = p.measureText(s);
        if (w > max) p.setTextScaleX(max / w);
        p.setTextAlign(align);
        p.setColor(color);
        c.drawText(s, x, y, p);
    }

    private void outlined(Canvas c, String s, float x, float y, float size) {
        p.setStyle(Paint.Style.STROKE);
        p.setStrokeJoin(Paint.Join.ROUND);
        p.setStrokeWidth(3.4f);
        text(c, s, x, y, size, 0xFF000000, Paint.Align.LEFT, 600);
        p.setStyle(Paint.Style.FILL);
        text(c, s, x, y, size, 0xFFFFFFFF, Paint.Align.LEFT, 600);
    }

    // ------------------------------------------------------------------ toques

    private Spot at(MotionEvent e) {
        final float k = getHeight() / H, x = e.getX() / k, y = e.getY() / k;
        for (Spot s : spots) if (s.at.contains(x, y)) return s;
        return null;
    }

    @Override
    public boolean onTouchEvent(MotionEvent e) {
        switch (e.getActionMasked()) {
            case MotionEvent.ACTION_DOWN:
                down = at(e);
                inside = down != null;
                dragY = e.getY();
                dragged = false;
                break;
            case MotionEvent.ACTION_MOVE:
                if (kind == LIST && above + below > 0) {
                    int n = (int) ((dragY - e.getY()) / (rowStep * getHeight() / H));
                    if (n != 0) {
                        dragY = e.getY();
                        dragged = true;
                        nativeTap(SCROLL, n, new byte[0]);
                    }
                }
                inside = !dragged && down != null && down.same(at(e));
                break;
            case MotionEvent.ACTION_UP:
                if (!dragged && down != null && down.same(at(e))) {
                    performClick();
                    nativeTap(down.what, down.row, down.text.getBytes(StandardCharsets.UTF_8));
                }
                down = null;
                break;
            case MotionEvent.ACTION_CANCEL:
                down = null;
                break;
            default:
        }
        invalidate();
        return true;  // nada llega a los botones de PS2 que quedan debajo
    }

    @Override public boolean performClick() { return super.performClick(); }
}

package org.ps2recomp.pes6;

import android.app.Activity;
import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.LinearGradient;
import android.graphics.Paint;
import android.graphics.Path;
import android.graphics.RectF;
import android.graphics.Shader;
import android.view.MotionEvent;
import android.view.View;

import java.util.ArrayList;
import java.util.List;

/** Lo común de las pantallas online que se tocan (Multijugador y FinalPartido): piezas con el estilo de los menús del juego, en 448 líneas, y toques. */
abstract class Tactil extends View {

    static final float H = 448, BAR = 36, HELP = 383, FOOT = 407;

    /** Algo que se puede tocar. */
    static final class Spot {
        final RectF at;
        final int what, row;
        final String text;
        Spot(float l, float t, float r, float b, int what, int row, String text) { at = new RectF(l, t, r, b); this.what = what; this.row = row; this.text = text; }
        boolean same(Spot o) { return o != null && what == o.what && row == o.row && name().equals(o.name()); }
        String name() { int cut = text.indexOf("   "); return cut < 0 ? text : text.substring(0, cut); }  // el ping cambia mientras se toca
    }

    final Paint p = new Paint(Paint.ANTI_ALIAS_FLAG | Paint.FILTER_BITMAP_FLAG);
    private final List<Spot> spots = new ArrayList<>();
    private Bitmap back;
    private Spot down;
    private boolean inside, dragged;
    private float dragY;  // desde dónde se cuenta la fila siguiente al arrastrar

    Tactil(Activity a) {
        super(a);
        p.setTypeface(Estilo.fuente(a));
    }

    protected abstract void tocado(Spot s);
    /** Se arrastró esa cantidad de filas de 36 líneas; true si se usó. */
    protected boolean arrastrar(float rows) { return false; }

    @Override protected void onSizeChanged(int w, int h, int oldW, int oldH) { back = w > 0 && h > 0 ? Fondo.de(w, h) : null; }

    boolean tocando() { return down != null; }
    void soltar() { down = null; }
    /** Lo dibujado hasta aquí queda de fondo: ya no se toca. */
    void soloFondo() { spots.clear(); }

    /** Fondo, título y franja de ayuda. Deja el lienzo en 448 líneas y devuelve su ancho. */
    float pagina(Canvas c, String title, String help) {
        final float k = getHeight() / H, w = getWidth() / k;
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
        return w;
    }

    void backButton(Canvas c, float left, int what) { flecha(c, Math.max(8, left - 76), 50, what); }

    /** Botón de volver, de 60 por 36. */
    void flecha(Canvas c, float l, float t, int what) {
        Spot s = add(l, t, l + 60, t + 36, what, 0, "");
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

    /** Marco azul y cabecera de un panel. */
    void marco(Canvas c, float x, float top, float r, float bottom, String title) {
        fill(c, x - 2, top - 2, r + 2, bottom + 2, 0xFF3C5679, 0xFF3C5679, true);
        fill(c, x, top, r, bottom, 0xFFB4B6B6, 0xFFB4B6B6, false);
        p.setShader(new LinearGradient(x, 0, r, 0, new int[] {0xFF22334D, 0xFF4B6A98, 0xFF22334D}, null, Shader.TileMode.CLAMP));
        c.drawRect(x, top, r, top + 26, p);
        p.setShader(null);
        text(c, title, (x + r) / 2, top + 19, 17, 0xFFFFFFFF, Paint.Align.CENTER, r - x - 20);
    }

    /** El fondo de la fila i de un panel. */
    void franja(Canvas c, int i, float x, float y, float r, float step) {
        if (i % 2 == 1) fill(c, x, y, r, y + step, 0xFFC4C8C6, 0xFFC4C8C6, false);
        fill(c, x, y, r, y + 1, 0xFF8B9294, 0xFF8B9294, false);
    }

    /** Marca redonda pegada al borde derecho de un botón. Devuelve lo que ocupa. */
    float marca(Canvas c, String s, RectF r, int color, float max) {
        size(15);
        float w = Math.min(p.measureText(s), max) + 16;
        p.setColor(color);
        c.drawRoundRect(new RectF(r.right - 8 - w, r.centerY() - 10.5f, r.right - 8, r.centerY() + 10.5f), 10.5f, 10.5f, p);
        text(c, s, r.right - 8 - w / 2, r.centerY() + 5, 15, 0xFFFFFFFF, Paint.Align.CENTER, w - 14);
        return w + 8;
    }

    Spot add(float l, float t, float r, float b, int what, int row, String text) {
        Spot s = new Spot(l, t, r, b, what, row, text);
        spots.add(s);
        return s;
    }

    boolean pressed(Spot s) { return inside && s.same(down); }

    /** Botón de lista del juego: gris verdoso, amarillo si es el elegido, o apagado si no se puede tocar. */
    void pill(Canvas c, RectF r, boolean on, boolean off) {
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

    void fill(Canvas c, float l, float t, float r, float b, int top, int bottom, boolean edge) {
        p.setShader(top == bottom ? null : new LinearGradient(0, t, 0, b, top, bottom, Shader.TileMode.CLAMP));
        p.setColor(edge ? 0xFF000000 : top);
        if (edge) { c.drawRect(l - 1, t - 1, r + 1, b + 1, p); p.setColor(top); }
        c.drawRect(l, t, r, b, p);
        p.setShader(null);
    }

    void size(float s) { p.setTextSize(s); p.setTextScaleX(1); }

    void text(Canvas c, String s, float x, float y, float size, int color, Paint.Align align, float max) {
        size(size);
        float w = p.measureText(s);
        if (w > max) p.setTextScaleX(max / w);
        p.setTextAlign(align);
        p.setColor(color);
        c.drawText(s, x, y, p);
    }

    void outlined(Canvas c, String s, float x, float y, float size) {
        p.setStyle(Paint.Style.STROKE);
        p.setStrokeJoin(Paint.Join.ROUND);
        p.setStrokeWidth(3.4f);
        text(c, s, x, y, size, 0xFF000000, Paint.Align.LEFT, 600);
        p.setStyle(Paint.Style.FILL);
        text(c, s, x, y, size, 0xFFFFFFFF, Paint.Align.LEFT, 600);
    }

    Spot at(MotionEvent e) {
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
                if (arrastrar((dragY - e.getY()) / (36 * getHeight() / H))) {
                    dragY = e.getY();
                    dragged = true;
                }
                inside = !dragged && down != null && down.same(at(e));
                break;
            case MotionEvent.ACTION_UP:
                if (!dragged && down != null && down.same(at(e))) {
                    performClick();
                    tocado(down);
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

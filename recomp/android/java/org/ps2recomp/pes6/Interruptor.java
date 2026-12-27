package org.ps2recomp.pes6;

import android.app.Activity;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.Path;
import android.graphics.drawable.Drawable;
import android.view.View;

/** Interruptor de dos casillas, X (apagado) y palomita (encendido). La elegida lleva el cursor amarillo del juego. */
final class Interruptor extends View {

    private final Paint pen = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Path mark = new Path();
    private final Drawable chosen, idle;
    private final int gap, stroke;

    Interruptor(Activity a, boolean on) {
        super(a);
        chosen = Estilo.tecla(a, true);
        idle = Estilo.tecla(a, false);
        gap = Estilo.dp(a, 8);
        stroke = Estilo.dp(a, 4);
        pen.setStyle(Paint.Style.STROKE);
        pen.setStrokeJoin(Paint.Join.MITER);
        setSelected(on);
    }

    @Override
    public void setSelected(boolean on) {
        super.setSelected(on);
        setContentDescription("PES 2026: " + (on ? Idioma.t("activado", "on") : Idioma.t("desactivado", "off")));
        invalidate();
    }

    @Override
    protected void onDraw(Canvas c) {
        int w = (getWidth() - gap) / 2;
        float r = getHeight() * .19f, y = getHeight() / 2f, x = w / 2f;
        mark.rewind();
        mark.moveTo(x - r, y - r); mark.lineTo(x + r, y + r);
        mark.moveTo(x + r, y - r); mark.lineTo(x - r, y + r);
        key(c, 0, w, !isSelected(), 0xFFC03428);
        x += w + gap;
        mark.rewind();
        mark.moveTo(x - r * 1.3f, y); mark.lineTo(x - r * .3f, y + r); mark.lineTo(x + r * 1.4f, y - r);
        key(c, w + gap, w, isSelected(), 0xFF2F8A3A);
    }

    private void key(Canvas c, int x, int w, boolean on, int color) {
        Drawable d = on ? chosen : idle;
        d.setBounds(x, 0, x + w, getHeight());
        d.draw(c);
        if (on) {
            pen.setStrokeWidth(stroke * 2);
            pen.setColor(0xFF000000);
            c.drawPath(mark, pen);
        }
        pen.setStrokeWidth(stroke);
        pen.setColor(on ? color : 0xFF7C8282);
        c.drawPath(mark, pen);
    }
}

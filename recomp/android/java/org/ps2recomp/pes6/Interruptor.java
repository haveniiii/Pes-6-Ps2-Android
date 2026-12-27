package org.ps2recomp.pes6;

import android.app.Activity;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.Path;
import android.graphics.drawable.GradientDrawable;
import android.view.View;

/** Interruptor con dos teclas de metal, como las opciones de PES6: X a la izquierda (apagado, rojo) y palomita a la derecha (encendido, dorado). */
final class Interruptor extends View {

    private final Paint pen = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Path mark = new Path();
    private final GradientDrawable off, on, idle;
    private final int gap;

    Interruptor(Activity a, boolean on) {
        super(a);
        off = Estilo.barra(a, 0xFFD9594C, 0xFF8E1F18);
        this.on = Estilo.barra(a, 0xFFF3D860, 0xFFC79A14);
        idle = Estilo.barra(a, 0xFFE9EAE8, 0xFFA9ADAE);
        gap = Estilo.dp(a, 4);
        pen.setStyle(Paint.Style.STROKE);
        pen.setStrokeCap(Paint.Cap.SQUARE);
        pen.setStrokeWidth(Estilo.dp(a, 4));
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
        int w = (getWidth() - gap) / 2, h = getHeight();
        float r = h * .17f, y = h / 2f, x = w / 2f;
        key(c, 0, w, isSelected() ? idle : off);
        mark.rewind();
        mark.moveTo(x - r, y - r); mark.lineTo(x + r, y + r);
        mark.moveTo(x + r, y - r); mark.lineTo(x - r, y + r);
        pen.setColor(isSelected() ? 0x552A2320 : Estilo.WHITE);
        c.drawPath(mark, pen);
        key(c, w + gap, w, isSelected() ? on : idle);
        x += w + gap;
        mark.rewind();
        mark.moveTo(x - r * 1.3f, y); mark.lineTo(x - r * .3f, y + r); mark.lineTo(x + r * 1.4f, y - r);
        pen.setColor(isSelected() ? Estilo.INK : 0x552A2320);
        c.drawPath(mark, pen);
    }

    private void key(Canvas c, int x, int w, GradientDrawable d) {
        d.setBounds(x, 0, x + w, getHeight());
        d.draw(c);
    }
}

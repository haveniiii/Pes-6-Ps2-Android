package org.ps2recomp.pes6;

import android.animation.ValueAnimator;
import android.app.Activity;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.view.View;

/** Interruptor rectangular: un bloque gris se desliza sobre un riel, amarillo con "Sí" al encender y oscuro con "No" al apagar. */
final class Interruptor extends View {

    private final Paint pen = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final String yes = Idioma.t("Sí", "On"), no = Idioma.t("No", "Off");
    private final int edge;
    private final ValueAnimator slide = new ValueAnimator();
    private float at;  // 0 apagado, 1 encendido

    Interruptor(Activity a, boolean on) {
        super(a);
        edge = Estilo.dp(a, 2);
        pen.setTypeface(Estilo.fuente(a));
        pen.setTextAlign(Paint.Align.CENTER);
        slide.setDuration(130);
        slide.addUpdateListener(v -> { at = (float) v.getAnimatedValue(); invalidate(); });
        setSelected(on);
        at = on ? 1 : 0;
    }

    @Override
    public void setSelected(boolean on) {
        boolean moves = on != isSelected() && isAttachedToWindow();
        super.setSelected(on);
        setContentDescription("PES 2026: " + (on ? Idioma.t("activado", "on") : Idioma.t("desactivado", "off")));
        slide.cancel();
        if (moves) {
            slide.setFloatValues(at, on ? 1 : 0);
            slide.start();
        } else at = on ? 1 : 0;
        invalidate();
    }

    @Override
    protected void onDraw(Canvas c) {
        int w = getWidth(), h = getHeight();
        float in = edge * 2, half = (w - in * 2) / 2, x = in + half * at;
        rect(c, 0, 0, w, h, 0xFF3C5679);                                // marco azul, como los paneles
        rect(c, edge, edge, w - edge, h - edge, 0xFF000000);
        rect(c, in, in, x, h - in, 0xFFD8C35C);                         // lo que el bloque deja a la izquierda: encendido
        rect(c, in, in, x, in + edge, 0xFF9C8426);
        rect(c, x + half, in, w - in, h - in, 0xFF45494B);              // y a la derecha: apagado
        rect(c, x + half, in, w - in, in + edge, 0xFF2A2D2E);
        c.save();
        c.clipRect(in, in, x, h - in);
        word(c, yes, x - half / 2, h, Estilo.INK);
        c.restore();
        c.save();
        c.clipRect(x + half, in, w - in, h - in);
        word(c, no, x + half * 1.5f, h, 0xFFE4E6E6);
        c.restore();

        rect(c, x - edge / 2f, in, x + half + edge / 2f, h - in, 0xFF000000);
        float l = x + edge / 2f, r = x + half - edge / 2f, t = in, b = h - in;
        rect(c, l, t, r, b, 0xFFB8C1C1);
        rect(c, l, t, r, t + edge, 0xFFE6EAEA);                         // luz arriba y a la izquierda, sombra abajo y a la derecha
        rect(c, l, t, l + edge, b, 0xFFE6EAEA);
        rect(c, l, b - edge, r, b, 0xFF7B8484);
        rect(c, r - edge, t, r, b, 0xFF7B8484);
        for (int i = -1; i <= 1; i++) {                                 // tres muescas para el dedo
            float m = (l + r) / 2 + i * edge * 4;
            rect(c, m - edge, t + h * .24f, m, b - h * .24f, 0xFF6E7777);
            rect(c, m, t + h * .24f, m + edge, b - h * .24f, 0xFFE6EAEA);
        }
    }

    private void rect(Canvas c, float l, float t, float r, float b, int color) {
        pen.setColor(color);
        if (r > l) c.drawRect(l, t, r, b, pen);
    }

    private void word(Canvas c, String s, float x, int h, int color) {
        pen.setColor(color);
        pen.setTextSize(h * .56f);
        c.drawText(s, x, h * .5f + h * .56f * .33f, pen);  // la mayúscula mide dos tercios de la letra
    }
}

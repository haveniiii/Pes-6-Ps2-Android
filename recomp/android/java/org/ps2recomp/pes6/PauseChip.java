package org.ps2recomp.pes6;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.RectF;
import android.graphics.Typeface;
import android.view.View;

/** Icono pequeño de la pausa online: arriba mientras está pedida, abajo con los segundos mientras dura. */
final class PauseChip extends View {
    private final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final RectF box = new RectF();
    private int note;
    private String text = "";

    PauseChip(Context context) {
        super(context);
        paint.setTypeface(Typeface.create("sans-serif-condensed", Typeface.BOLD));
    }

    void show(int now, String rival) {
        if (now == note) return;
        note = now;
        int what = now & 7, left = now >> 4 & 15, seconds = now >> 8;
        String who = (now & 8) != 0 ? Idioma.t("TÚ", "YOU") : rival.toUpperCase();
        text = what == 1 ? who : what == 2 ? String.format("%d:%02d   %s: %s", seconds / 60, seconds % 60, who, left == 1 ? Idioma.t("queda 1", "1 left") : Idioma.t("quedan " + left, left + " left"))
                : what == 3 ? Idioma.t("No te quedan pausas", "You have no pauses left") : what == 4 ? String.format(Idioma.t("Listo. Falta %s   %d:%02d", "Ready. Waiting for %s   %d:%02d"), rival, seconds / 60, seconds % 60) : "";
        invalidate();
    }

    @Override
    protected void onDraw(Canvas canvas) {
        int what = note & 7;
        if (what == 0) return;
        float u = getHeight() / 100f, h = 5.4f * u, bars = what == 3 ? 0 : 3.4f * u;
        paint.setTextSize(3.2f * u);
        float w = 2.4f * u + bars + paint.measureText(text) + 2.4f * u, x = (getWidth() - w) / 2, y = what == 2 || what == 4 ? getHeight() - h - 1.5f * u : 2 * u;
        box.set(x, y, x + w, y + h);
        paint.setColor(0xD0202228);
        canvas.drawRoundRect(box, u, u, paint);
        paint.setColor(0xFFF2B632);
        if (bars > 0) {
            canvas.drawRect(x + 2 * u, y + 1.4f * u, x + 2.9f * u, y + h - 1.4f * u, paint);
            canvas.drawRect(x + 3.7f * u, y + 1.4f * u, x + 4.6f * u, y + h - 1.4f * u, paint);
        }
        paint.setColor(0xFFFFFFFF);
        canvas.drawText(text, x + 2.4f * u + bars, y + h / 2 + 1.15f * u, paint);
    }
}

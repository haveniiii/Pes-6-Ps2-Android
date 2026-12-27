package org.ps2recomp.pes6;

import android.app.Activity;
import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Paint;
import android.graphics.RectF;
import android.view.View;
import android.widget.FrameLayout;

/** Dibuja lo que lleva dentro en 448 líneas, las de la PS2, y lo agranda suavizado: así se ven los menús del juego en el teléfono. */
final class Pantalla extends FrameLayout {

    private static final int LINES = 448;

    private final Paint smooth = new Paint(Paint.FILTER_BITMAP_FLAG);
    private Bitmap low;

    Pantalla(Activity a) {
        super(a);
        setLayerType(View.LAYER_TYPE_SOFTWARE, null);  // cualquier cambio de adentro vuelve a pasar por dispatchDraw
    }

    @Override
    protected void onSizeChanged(int w, int h, int oldW, int oldH) {
        super.onSizeChanged(w, h, oldW, oldH);
        low = w <= 0 || h <= 0 ? null : Bitmap.createBitmap(Math.max(1, w * LINES / h), LINES, Bitmap.Config.ARGB_8888);
    }

    @Override
    protected void dispatchDraw(Canvas canvas) {
        if (low == null) return;
        Canvas c = new Canvas(low);
        c.drawColor(Color.BLACK);
        c.scale((float) low.getWidth() / getWidth(), (float) LINES / getHeight());
        super.dispatchDraw(c);
        canvas.drawBitmap(low, null, new RectF(0, 0, getWidth(), getHeight()), smooth);
    }
}

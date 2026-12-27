package org.ps2recomp.pes6;

import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Paint;

import java.util.Random;

/** Fondo de los menús propios, con el aire del modo edición de PES6: sepia con franjas finas, hileras de puntos y llamas en los bordes. */
final class Fondo {

    private static final int H = 224;  // la mitad de las líneas: en el juego también es una textura chica y borrosa
    private static Bitmap last;

    private Fondo() {}

    static Bitmap de(int width, int height) {
        int w = Math.max(1, H * width / Math.max(1, height));
        if (last == null || last.getWidth() != w) last = pintar(w);
        return last;
    }

    private static Bitmap pintar(int w) {
        float[] lattice = new float[4096], rows = new float[H];
        Random r = new Random(6);
        for (int i = 0; i < lattice.length; i++) lattice[i] = r.nextFloat();
        for (int y = 0; y < H; y++) rows[y] = (r.nextFloat() - .5f) * .16f + ((y / 5) % 2 == 0 ? .03f : -.03f);
        int[] px = new int[w * H];
        for (int y = 0; y < H; y++)
            for (int x = 0; x < w; x++) {
                float u = (float) x / w, v = (float) y / H;
                float light = .38f + .34f * ruido(lattice, u * 3 + 7, v * 1.5f) + rows[y] + .05f * ruido(lattice, x * .35f, 90);
                float cr = 40 + 158 * light, cg = 24 + 128 * light, cb = 10 + 96 * light;
                // Llamas: dos esquinas, con el borde torcido por el ruido.
                float bend = ruido(lattice, x * .022f + 20, y * .022f + 3), fine = ruido(lattice, x * .06f + bend * 5, y * .06f + 40);
                float corner = Math.max(1 - (float) Math.hypot(u * 3.4f, v * 1.05f), 1 - (float) Math.hypot((1 - u) * 3.2f, (1 - v) * 1.0f));
                float ridge = 1 - Math.abs(2 * ruido(lattice, x * .03f + fine * 1.6f + 50, y * .03f + bend * 2) - 1);
                float fire = Math.min(1, Math.max(0, corner * 1.5f + ridge * .9f - .95f + (fine - .5f) * .5f));
                if (corner <= 0) fire *= Math.max(0, 1 + corner * 3);
                float k = Math.min(1, fire * 1.4f), hot = Math.max(0, fire * 1.7f - .7f);
                cr += (232 - cr) * k; cg += (142 - cg) * k; cb += (36 - cb) * k;
                cr += (255 - cr) * hot; cg += (222 - cg) * hot; cb += (112 - cb) * hot;
                px[y * w + x] = Color.rgb(tope(cr), tope(cg), tope(cb));
            }
        Bitmap b = Bitmap.createBitmap(w, H, Bitmap.Config.ARGB_8888);
        b.setPixels(px, 0, w, 0, 0, w, H);
        Canvas c = new Canvas(b);
        Paint p = new Paint(Paint.ANTI_ALIAS_FLAG);
        p.setColor(0x48E8A050);
        for (int row : new int[] {30, 102, 154, 192})
            for (int x = row % 7; x < w; x += 9) if ((x / 9 + row) % 23 > 3) c.drawCircle(x, row, 2.6f, p);
        for (int i = 0; i < 14; i++) {  // chispas
            p.setColor(i % 2 == 0 ? 0x80FFE0A0 : 0x60FFC070);
            c.drawCircle(r.nextFloat() * w, r.nextFloat() * H, 1.5f + r.nextFloat() * 3, p);
        }
        return b;
    }

    private static int tope(float v) { return Math.max(0, Math.min(255, (int) v)); }

    /** Ruido suave de 0 a 1. */
    private static float ruido(float[] t, float x, float y) {
        int i = (int) Math.floor(x), j = (int) Math.floor(y);
        float a = x - i, b = y - j;
        a = a * a * (3 - 2 * a);
        b = b * b * (3 - 2 * b);
        float top = t[i * 131 + j * 977 & 4095] * (1 - a) + t[(i + 1) * 131 + j * 977 & 4095] * a;
        float low = t[i * 131 + (j + 1) * 977 & 4095] * (1 - a) + t[(i + 1) * 131 + (j + 1) * 977 & 4095] * a;
        return top * (1 - b) + low * b;
    }
}

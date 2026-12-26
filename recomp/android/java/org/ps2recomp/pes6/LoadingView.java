package org.ps2recomp.pes6;

import android.content.Context;
import android.graphics.Bitmap;
import android.graphics.BlurMaskFilter;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.LinearGradient;
import android.graphics.Paint;
import android.graphics.Path;
import android.graphics.RadialGradient;
import android.graphics.RectF;
import android.graphics.Shader;
import android.graphics.Typeface;
import android.os.SystemClock;
import android.view.View;

/** Carga del partido online, con el aire de los menús de PES6 (dibujada aquí: no usa nada del disco). Medidas en 1080 de alto. */
class LoadingView extends View {

    private static final String[] TIPS = {
        Idioma.t("Quien reta elige la configuración del partido.", "The challenger chooses the match settings."),
        Idioma.t("Cada jugador conserva su propia cámara y sus ajustes de pantalla.", "Each player keeps their own camera and screen settings."),
        Idioma.t("Tras un gol, el rival puede saltar la repetición con START a los 10 segundos.", "After a goal, the opponent can skip the replay with START after 10 seconds."),
        Idioma.t("Con WiFi o buena señal, los botones responden más rápido.", "With WiFi or a good signal, the buttons respond faster."),
    };
    private static final int GOLD = 0xFFE3BC2C, INK = 0xFF2A2320;

    private final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG | Paint.FILTER_BITMAP_FLAG);
    private final Typeface font = Typeface.create("sans-serif-condensed", Typeface.BOLD);
    private final String home, away, rival;
    private final long start = SystemClock.uptimeMillis();
    private Bitmap back;
    private int loaded;     // 0..100
    private float bar;      // lo dibujado: alcanza a `loaded` de a poco

    LoadingView(Context context, String rival, boolean isHome) {
        super(context);
        this.rival = rival;
        home = isHome ? Idioma.t("TÚ", "YOU") : rival;
        away = isHome ? rival : Idioma.t("TÚ", "YOU");
        setContentDescription(Idioma.t("Preparando el partido contra ", "Preparing the match against ") + rival);
    }

    void setLoaded(int percent) { loaded = Math.max(loaded, Math.min(100, percent)); }

    @Override
    protected void onSizeChanged(int w, int h, int oldW, int oldH) {
        if (w <= 0 || h <= 0) return;
        back = fondo(w, h);
    }

    /** El fondo dorado con cintas; también es el de Estilo. */
    static Bitmap fondo(int w, int h) {
        Bitmap back = Bitmap.createBitmap(Math.max(1, w / 2), Math.max(1, h / 2), Bitmap.Config.ARGB_8888);  // es difuso: la mitad basta
        Canvas c = new Canvas(back);
        c.scale(h / 2160f, h / 2160f);
        paintBack(c, w * 1080f / h);
        return back;
    }

    private static void paintBack(Canvas c, float w) {
        Paint p = new Paint(Paint.ANTI_ALIAS_FLAG);
        p.setShader(new LinearGradient(0, 0, w * .25f, 1080, new int[] {0xFFF8E7B4, 0xFFEBC583, 0xFFCF9650, 0xFF8F5A2C}, new float[] {0, .35f, .7f, 1}, Shader.TileMode.CLAMP));
        c.drawRect(0, 0, w, 1080, p);
        p.setShader(new RadialGradient(w * .62f, 300, w * .5f, 0xCCFFF6D8, 0x00FFF6D8, Shader.TileMode.CLAMP));
        c.drawRect(0, 0, w, 1080, p);
        p.setShader(null);
        java.util.Random r = new java.util.Random(6);
        for (int i = 0; i < 46; i++) {  // estelas
            float y = 90 + r.nextFloat() * 860, x = r.nextFloat() * w - w * .3f, len = w * (.3f + r.nextFloat() * .8f);
            p.setShader(new LinearGradient(x, 0, x + len, 0, new int[] {0, (r.nextInt(3) == 0 ? 0x38805020 : 0x50FFF3CC), 0}, null, Shader.TileMode.CLAMP));
            c.drawRect(x, y, x + len, y + 2 + r.nextFloat() * 12, p);
        }
        p.setShader(null);
        p.setStyle(Paint.Style.STROKE);
        for (int i = 0; i < 7; i++) {  // cintas
            Path ribbon = new Path();
            ribbon.moveTo(-60, 1000 - i * 34);
            ribbon.cubicTo(w * .3f, 560 + i * 26, w * .62f, 980 - i * 46, w + 60, 420 + i * 60);
            p.setStrokeWidth(4 + (i * 13) % 26);
            p.setColor(i % 2 == 0 ? 0x30704018 : 0x58FFEDB4);
            c.drawPath(ribbon, p);
        }
        p.setStyle(Paint.Style.FILL);
        p.setMaskFilter(new BlurMaskFilter(5, BlurMaskFilter.Blur.NORMAL));
        for (int i = 0; i < 16; i++) {  // orbes
            p.setColor(i % 3 == 0 ? 0x4C8A5020 : 0xAAFFF4CF);
            c.drawCircle(r.nextFloat() * w, 140 + r.nextFloat() * 800, i % 3 == 0 ? 22 + r.nextFloat() * 40 : 4 + r.nextFloat() * 9, p);
        }
    }

    private void text(Canvas c, String s, float x, float y, float size, int color, Paint.Align align, float max) {
        paint.setShader(null);
        paint.setTypeface(font);
        paint.setTextSize(size);
        paint.setTextAlign(align);
        paint.setTextScaleX(1);
        float w = paint.measureText(s);
        if (w > max) paint.setTextScaleX(max / w);
        boolean light = Color.red(color) > 128;
        paint.setShadowLayer(light ? 5 : 0, 2, 3, light ? 0xCC000000 : 0);
        paint.setColor(color);
        c.drawText(s, x, y, paint);
        paint.clearShadowLayer();
    }

    private void box(Canvas c, float l, float t, float r, float b, int top, int bottom, float round) {
        paint.setShader(new LinearGradient(0, t, 0, b, top, bottom, Shader.TileMode.CLAMP));
        c.drawRoundRect(new RectF(l, t, r, b), round, round, paint);
        paint.setShader(null);
    }

    private void team(Canvas c, float l, float r, String side, String name, int color, int dark) {
        box(c, l - 4, 296, r + 4, 484, 0xFF1C1C22, 0xFF1C1C22, 10);
        box(c, l, 300, r, 356, color, dark, 8);
        text(c, side, (l + r) / 2, 343, 40, Color.WHITE, Paint.Align.CENTER, r - l - 40);
        box(c, l, 360, r, 480, 0xFFF2F2EE, 0xFFB9BBBC, 6);
        text(c, name, (l + r) / 2, 442, 62, INK, Paint.Align.CENTER, r - l - 50);
    }

    @Override
    protected void onDraw(Canvas canvas) {
        if (back == null) return;
        paint.setColor(Color.WHITE);
        canvas.drawBitmap(back, null, new RectF(0, 0, getWidth(), getHeight()), paint);
        float k = getHeight() / 1080f, w = getWidth() / k, mid = w / 2;
        canvas.save();
        canvas.scale(k, k);

        box(canvas, 0, 0, w, 92, 0xFF45454A, 0xFF232327, 0);
        box(canvas, 0, 92, w, 96, GOLD, 0xFF8A6A10, 0);
        text(canvas, Idioma.t("PARTIDO ONLINE", "ONLINE MATCH"), 130, 66, 52, Color.WHITE, Paint.Align.LEFT, w * .6f);

        float half = Math.min(620, w * .36f);
        team(canvas, mid - 80 - half, mid - 80, Idioma.t("LOCAL", "HOME"), home, 0xFF5C86C4, 0xFF24427C);
        team(canvas, mid + 80, mid + 80 + half, Idioma.t("VISITANTE", "AWAY"), away, 0xFFC96A5C, 0xFF7C2A24);
        box(canvas, mid - 58, 352, mid + 58, 428, 0xFF55555C, 0xFF26262B, 12);
        text(canvas, "VS", mid, 409, 54, Color.WHITE, Paint.Align.CENTER, 100);

        boolean ready = loaded >= 100;
        String[] steps = {Idioma.t("Rival encontrado", "Opponent found"), Idioma.t("Preparando el partido", "Preparing the match"), Idioma.t("Esperando a ", "Waiting for ") + rival};
        int now = ready ? 2 : 1;
        float l = mid - 430, r = mid + 430;
        for (int i = 0; i < 3; i++) {
            float t = 560 + i * 82;
            box(canvas, l - 4, t - 4, r + 4, t + 70, 0xFF33302E, 0xFF33302E, 8);
            box(canvas, l, t, r, t + 66, i == now ? 0xFFF3D860 : 0xFFE9EAE8, i == now ? 0xFFC79A14 : 0xFFA9ADAE, 6);
            text(canvas, steps[i], l + 34, t + 48, 44, i > now ? 0xFF77736F : INK, Paint.Align.LEFT, 640);
            if (i < now) text(canvas, Idioma.t("LISTO", "READY"), r - 34, t + 47, 38, 0xFF2F6B2F, Paint.Align.RIGHT, 160);
            else if (i == 1) text(canvas, loaded + " %", r - 34, t + 48, 42, INK, Paint.Align.RIGHT, 160);
        }

        bar += (loaded - bar) * .12f;
        box(canvas, l - 4, 836, r + 4, 872, 0xFF1C1C22, 0xFF3A3A40, 8);
        float end = l + (r - l) * bar / 100;
        if (end > l + 8) box(canvas, l, 840, end, 868, 0xFFFFE98A, 0xFFD09A10, 6);
        long time = SystemClock.uptimeMillis() - start;
        float glow = l + (r - l) * ((time % 1600) / 1600f);  // siempre se mueve: se nota que no está colgado
        canvas.save();
        canvas.clipRect(l, 840, r, 868);
        paint.setShader(new LinearGradient(glow - 90, 0, glow + 90, 0, new int[] {0, 0x90FFFFFF, 0}, null, Shader.TileMode.CLAMP));
        canvas.drawRect(glow - 90, 840, glow + 90, 868, paint);
        paint.setShader(null);
        canvas.restore();

        box(canvas, 0, 944, w, 948, GOLD, 0xFF8A6A10, 0);
        box(canvas, 0, 948, w, 1022, 0xFFDADCDC, 0xFF9DA1A2, 0);
        text(canvas, TIPS[(int) (time / 5000 % TIPS.length)], mid, 1000, 42, INK, Paint.Align.CENTER, w - 280);
        box(canvas, 0, 1022, w, 1080, 0xFF232327, 0xFF000000, 0);
        text(canvas, Idioma.HD_TEXT, mid, 1060, 26, 0xFFC8C8C8, Paint.Align.CENTER, w - 280);  // lo pide su licencia
        canvas.restore();
        postInvalidateDelayed(33);
    }
}

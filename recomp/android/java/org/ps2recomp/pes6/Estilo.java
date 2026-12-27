package org.ps2recomp.pes6;

import android.app.Activity;
import android.graphics.Canvas;
import android.graphics.ColorFilter;
import android.graphics.Paint;
import android.graphics.Path;
import android.graphics.PixelFormat;
import android.graphics.Rect;
import android.graphics.Typeface;
import android.graphics.drawable.BitmapDrawable;
import android.graphics.drawable.ColorDrawable;
import android.graphics.drawable.Drawable;
import android.graphics.drawable.GradientDrawable;
import android.graphics.drawable.LayerDrawable;
import android.graphics.drawable.StateListDrawable;
import android.util.DisplayMetrics;
import android.view.Gravity;
import android.view.View;
import android.view.ViewGroup.LayoutParams;
import android.widget.FrameLayout;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;

import java.util.function.IntConsumer;

/**
 * Pantallas propias (aviso, comentarios, ajustes, primer inicio) con las piezas de los menús de PES6: título blanco con borde negro, paneles
 * grises de marco azul, opciones en píldora con la elegida en amarillo, franja de ayuda gris y banda negra. Todo se dibuja aquí en 448
 * líneas (Pantalla). La letra es la de PES6 HD Text (tools/letra_hd.py): Mod PES6 HD Text Original creado por PityCharly.
 */
final class Estilo {

    static final int GOLD = 0xFFE3BC2C, INK = 0xFF1A1A1A, WHITE = 0xFFFFFFFF;
    private static final int NAVY = 0xFF3C5679, GREY = 0xFFB4B6B6, PILL = 0xFFB8C1C1, CURSOR = 0xFFD8C35C;

    private static final String AYUDA = "ayuda", CENTRO = "centro";

    private static Typeface font;

    private Estilo() {}

    static void ayuda(Activity a, String s) { ((TextView) a.getWindow().getDecorView().findViewWithTag(AYUDA)).setText(s); }

    static int dp(Activity a, float v) { return Math.round(v * a.getResources().getDisplayMetrics().density); }

    /** Barra de título, contenido al centro, franja de ayuda y banda negra, como en los menús del juego. Devuelve el contenido. */
    static LinearLayout pagina(Activity a, String title, String side, String help) {
        DisplayMetrics m = a.getResources().getDisplayMetrics();
        LinearLayout page = new LinearLayout(a);
        page.setOrientation(LinearLayout.VERTICAL);
        page.setFitsSystemWindows(true);  // la barra de gestos tapaba la franja de ayuda

        LinearLayout top = new LinearLayout(a);
        top.setGravity(Gravity.CENTER_VERTICAL);
        top.setPadding(dp(a, 40), 0, dp(a, 40), 0);
        top.setBackgroundColor(0xFF323332);
        top.addView(contorno(a, title, 23, WHITE), new LinearLayout.LayoutParams(0, LayoutParams.WRAP_CONTENT, 1));
        top.addView(contorno(a, side, 17, CURSOR));
        page.addView(top, new LinearLayout.LayoutParams(LayoutParams.MATCH_PARENT, dp(a, 36)));
        page.addView(linea(a, 0xFFE5AF50), new LinearLayout.LayoutParams(LayoutParams.MATCH_PARENT, dp(a, 1.5f)));

        LinearLayout box = new LinearLayout(a);
        box.setOrientation(LinearLayout.VERTICAL);
        box.setPadding(dp(a, 24), dp(a, 10), dp(a, 24), dp(a, 10));
        LinearLayout center = new LinearLayout(a);
        center.setGravity(Gravity.CENTER);
        center.addView(box, new LinearLayout.LayoutParams(Math.min(dp(a, 720), m.widthPixels), LayoutParams.WRAP_CONTENT));
        ScrollView scroll = new ScrollView(a);
        scroll.setFillViewport(true);
        FrameLayout middle = new FrameLayout(a);
        middle.setTag(CENTRO);
        middle.setBackground(new BitmapDrawable(a.getResources(), Fondo.de(Math.max(m.widthPixels, m.heightPixels), Math.min(m.widthPixels, m.heightPixels))));
        scroll.addView(center);
        middle.addView(scroll);
        page.addView(middle, new LinearLayout.LayoutParams(LayoutParams.MATCH_PARENT, 0, 1));

        page.addView(linea(a, 0xFF000000), new LinearLayout.LayoutParams(LayoutParams.MATCH_PARENT, dp(a, 2)));
        TextView bottom = texto(a, help, 16, INK, false);
        bottom.setGravity(Gravity.CENTER);
        bottom.setTag(AYUDA);
        bottom.setBackground(degradado(0xFFC2C2C2, 0xFFA9A9A9));
        page.addView(bottom, new LinearLayout.LayoutParams(LayoutParams.MATCH_PARENT, dp(a, 24)));
        page.addView(linea(a, 0xFF000000), new LinearLayout.LayoutParams(LayoutParams.MATCH_PARENT, dp(a, 14)));
        page.addOnLayoutChangeListener((v, l, t, right, b, ol, ot, or, ob) -> {  // con el teclado abierto, el lugar es para el texto
            int show = page.getPaddingBottom() > page.getHeight() / 4 ? View.GONE : View.VISIBLE;
            if (top.getVisibility() != show) page.post(() -> { top.setVisibility(show); bottom.setVisibility(show); });
        });
        Pantalla low = new Pantalla(a);
        low.addView(page);
        a.setContentView(low);
        return box;
    }

    static TextView texto(Activity a, String s, float size, int color, boolean bold) { return letra(a, new TextView(a), s, size, color, bold); }

    /** Letra con borde negro, como los títulos del juego. */
    static TextView contorno(Activity a, String s, float size, int color) {
        int edge = dp(a, 3.4f);
        TextView t = letra(a, new TextView(a) {
            @Override
            protected void onDraw(Canvas c) {
                Paint p = getPaint();
                float thin = p.getStrokeWidth();
                p.setStyle(Paint.Style.STROKE);
                p.setStrokeJoin(Paint.Join.ROUND);
                p.setStrokeWidth(edge);
                c.save();
                c.translate(getCompoundPaddingLeft(), getExtendedPaddingTop());
                p.setColor(0xFF000000);
                getLayout().draw(c);
                c.restore();
                p.setStyle(Paint.Style.FILL_AND_STROKE);
                p.setStrokeWidth(thin);
                super.onDraw(c);
            }
        }, s, size, color, false);
        t.setPadding(edge, 0, edge, 0);
        return t;
    }

    static Typeface fuente(Activity a) {
        if (font == null) font = Typeface.createFromAsset(a.getAssets(), "letra_hd.ttf");
        return font;
    }

    /** size es el alto de la letra del juego, de borde a borde; bold la engorda un poco. */
    static <T extends TextView> T letra(Activity a, T t, String s, float size, int color, boolean bold) {
        t.setText(s);
        t.setTextSize(size);
        t.setTextColor(color);
        t.setTypeface(fuente(a));
        t.setIncludeFontPadding(false);
        t.getPaint().setStyle(Paint.Style.FILL_AND_STROKE);
        t.getPaint().setStrokeWidth(t.getTextSize() * (bold ? .035f : .02f));
        return t;
    }

    /** Un panel del juego: cabecera azul y el texto sobre gris. El texto es el segundo hijo. */
    static LinearLayout bloque(Activity a, String title, String body) {
        LinearLayout b = panel(a, title);
        TextView t = texto(a, body, 17, INK, false);
        t.setTextScaleX(.86f);  // el juego también angosta los textos largos
        t.setPadding(dp(a, 8), dp(a, 4), dp(a, 8), dp(a, 5));
        b.addView(t);
        return b;
    }

    static LinearLayout panel(Activity a, String title) {
        LinearLayout b = new LinearLayout(a);
        b.setOrientation(LinearLayout.VERTICAL);
        b.setBackground(barra(a, GREY, GREY));
        b.setPadding(dp(a, 3), dp(a, 3), dp(a, 3), dp(a, 3));
        TextView head = texto(a, title, 18, WHITE, false);
        head.setGravity(Gravity.CENTER);
        head.setPadding(0, dp(a, 2), 0, dp(a, 2));
        head.setBackground(new GradientDrawable(GradientDrawable.Orientation.LEFT_RIGHT, new int[] {0xFF22334D, 0xFF4B6A98, 0xFF22334D}));
        b.addView(head, new LinearLayout.LayoutParams(LayoutParams.MATCH_PARENT, LayoutParams.WRAP_CONTENT));
        LinearLayout.LayoutParams p = new LinearLayout.LayoutParams(LayoutParams.MATCH_PARENT, LayoutParams.WRAP_CONTENT);
        p.bottomMargin = dp(a, 6);
        b.setLayoutParams(p);
        return b;
    }

    static GradientDrawable degradado(int top, int bottom) { return new GradientDrawable(GradientDrawable.Orientation.TOP_BOTTOM, new int[] {top, bottom}); }

    /** Fondo de panel: marco azul de esquinas rectas y filo negro por dentro. */
    static Drawable barra(Activity a, int top, int bottom) {
        GradientDrawable d = degradado(top, bottom);
        d.setStroke(dp(a, 1), 0xFF000000);
        LayerDrawable l = new LayerDrawable(new Drawable[] {new ColorDrawable(NAVY), d});
        int in = dp(a, 2);
        l.setLayerInset(1, in, in, in, in);
        return l;
    }

    /** La firma en la pestaña negra del juego, que sale de la franja de ayuda. */
    static void firma(Activity a, String s) {
        TextView t = contorno(a, s, 23, WHITE);
        int slope = dp(a, 30);
        t.setGravity(Gravity.CENTER);
        t.setPadding(slope + dp(a, 14), dp(a, 5), slope + dp(a, 14), dp(a, 3));
        t.setBackground(new Dibujo() {
            @Override
            void pintar(Canvas c, Rect r) {
                Path p = new Path();
                p.moveTo(r.left, r.bottom);
                p.quadTo(r.left + slope * .6f, r.bottom - r.height() * .1f, r.left + slope, r.top);
                p.lineTo(r.right - slope, r.top);
                p.quadTo(r.right - slope * .6f, r.bottom - r.height() * .1f, r.right, r.bottom);
                p.close();
                pen.setColor(0xFF000000);
                c.drawPath(p, pen);
            }
        });
        FrameLayout middle = a.getWindow().getDecorView().findViewWithTag(CENTRO);
        middle.addView(t, new FrameLayout.LayoutParams(LayoutParams.WRAP_CONTENT, LayoutParams.WRAP_CONTENT, Gravity.BOTTOM | Gravity.CENTER_HORIZONTAL));
        t.measure(0, 0);
        middle.getChildAt(0).setPadding(0, 0, 0, t.getMeasuredHeight());  // el contenido no queda debajo
    }

    private abstract static class Dibujo extends Drawable {
        final Paint pen = new Paint(Paint.ANTI_ALIAS_FLAG);
        abstract void pintar(Canvas c, Rect r);
        @Override public void draw(Canvas c) { pintar(c, getBounds()); }
        @Override public void setAlpha(int alpha) {}
        @Override public void setColorFilter(ColorFilter f) {}
        @Override public int getOpacity() { return PixelFormat.TRANSLUCENT; }
    }

    static View linea(Activity a, int color) {
        View v = new View(a);
        v.setBackgroundColor(color);
        return v;
    }

    static View boton(Activity a, String s, boolean main, View.OnClickListener click) {
        TextView t = texto(a, s, 25, INK, false);
        t.setGravity(Gravity.CENTER);
        t.setMinHeight(dp(a, 48));
        int side = dp(a, 26);
        t.setPadding(side, 0, side, 0);
        t.setBackground(fondoBoton(a, main));
        return tocable(a, t, click);
    }

    /** Gris, o amarillo si es la opción marcada; al tocarla o llegar con un mando también se pone amarilla. */
    private static Drawable fondoBoton(Activity a, boolean main) {
        StateListDrawable s = new StateListDrawable();
        s.addState(new int[] {android.R.attr.state_pressed}, tecla(a, true));
        s.addState(new int[] {android.R.attr.state_focused}, tecla(a, true));
        s.addState(new int[] {}, tecla(a, main));
        return s;
    }

    /** Píldora plana de borde negro. La marcada: amarilla, de borde oliva y con un halo claro. */
    static Drawable tecla(Activity a, boolean on) {
        GradientDrawable halo = pastilla(a, 0x90D8DDDA, 0xFF39444A, 1.5f), key = pastilla(a, on ? CURSOR : PILL, on ? 0xFF9C8426 : 0xFF14181A, on ? 3.5f : 1.8f);
        LayerDrawable l = new LayerDrawable(on ? new Drawable[] {halo, key} : new Drawable[] {key});
        int in = dp(a, on ? 3 : 5);
        l.setLayerInset(on ? 1 : 0, in, in, in, in);
        return l;
    }

    private static GradientDrawable pastilla(Activity a, int color, int edge, float width) {
        GradientDrawable d = degradado(color, color);
        d.setCornerRadius(dp(a, 40));
        d.setStroke(dp(a, width), edge);
        return d;
    }

    /** Fila: título claro sobre azul a la izquierda y lo demás sobre gris. */
    static LinearLayout fila(Activity a, String title, int titleDp) {
        LinearLayout row = new LinearLayout(a);
        row.setBackground(barra(a, GREY, GREY));
        row.setPadding(dp(a, 3), dp(a, 3), dp(a, 3), dp(a, 3));
        TextView head = texto(a, title, 19, WHITE, false);
        head.setGravity(Gravity.CENTER_VERTICAL);
        head.setTextScaleX(.9f);
        head.setPadding(dp(a, 10), 0, dp(a, 4), 0);
        head.setBackground(new GradientDrawable(GradientDrawable.Orientation.LEFT_RIGHT, new int[] {0xFF4B6A98, 0xFF22334D}));
        row.addView(head, new LinearLayout.LayoutParams(dp(a, titleDp), LayoutParams.MATCH_PARENT));
        LinearLayout.LayoutParams p = new LinearLayout.LayoutParams(LayoutParams.MATCH_PARENT, LayoutParams.WRAP_CONTENT);
        p.bottomMargin = dp(a, 6);
        row.setLayoutParams(p);
        return row;
    }

    /** Fila para elegir una opción. */
    static View opciones(Activity a, String title, String[] names, int chosen, IntConsumer pick) {
        LinearLayout row = fila(a, title, 150), all = new LinearLayout(a);
        all.setPadding(dp(a, 4), dp(a, 5), dp(a, 4), dp(a, 5));
        for (int i = 0; i < names.length; i++) {
            int me = i;
            View v = boton(a, names[i], i == chosen, x -> {
                for (int k = 0; k < all.getChildCount(); k++) {
                    all.getChildAt(k).setBackground(fondoBoton(a, k == me));
                    all.getChildAt(k).setSelected(k == me);
                }
                pick.accept(me);
            });
            v.setPadding(0, 0, 0, 0);
            v.setSelected(i == chosen);
            LinearLayout.LayoutParams p = new LinearLayout.LayoutParams(0, LayoutParams.WRAP_CONTENT, 1);
            p.setMargins(dp(a, 4), 0, dp(a, 4), 0);
            all.addView(v, p);
        }
        row.addView(all, new LinearLayout.LayoutParams(0, LayoutParams.WRAP_CONTENT, 1));
        return row;
    }

    static View tocable(Activity a, View v, View.OnClickListener click) {
        v.setClickable(true);
        v.setFocusable(true);
        v.setOnClickListener(click);
        LinearLayout.LayoutParams p = new LinearLayout.LayoutParams(LayoutParams.WRAP_CONTENT, LayoutParams.WRAP_CONTENT);
        p.rightMargin = dp(a, 12);
        v.setLayoutParams(p);
        return v;
    }
}

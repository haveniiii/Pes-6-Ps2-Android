package org.ps2recomp.pes6;

import android.app.Activity;
import android.graphics.Typeface;
import android.graphics.drawable.BitmapDrawable;
import android.graphics.drawable.GradientDrawable;
import android.util.DisplayMetrics;
import android.view.Gravity;
import android.view.View;
import android.view.ViewGroup.LayoutParams;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;

import java.util.function.IntConsumer;

/**
 * Pantallas propias (aviso, comentarios, primer inicio, interruptor) con el aire de los menús de PES6, como LoadingView: fondo dorado,
 * barras de metal y selección amarilla. Todo dibujado aquí; no usa imágenes ni letras del juego.
 */
final class Estilo {

    static final int GOLD = 0xFFE3BC2C, INK = 0xFF2A2320, WHITE = 0xFFFFFFFF;
    private static final Typeface FONT = Typeface.create("sans-serif-condensed", Typeface.BOLD);

    private static final String AYUDA = "ayuda";

    private Estilo() {}

    static void ayuda(Activity a, String s) { ((TextView) a.getWindow().getDecorView().findViewWithTag(AYUDA)).setText(s); }

    static int dp(Activity a, float v) { return Math.round(v * a.getResources().getDisplayMetrics().density); }

    /** Barra de título, contenido al centro y franja de ayuda abajo, como en los menús del juego. Devuelve el contenido. */
    static LinearLayout pagina(Activity a, String title, String side, String help) {
        DisplayMetrics m = a.getResources().getDisplayMetrics();
        LinearLayout page = new LinearLayout(a);
        page.setOrientation(LinearLayout.VERTICAL);
        page.setFitsSystemWindows(true);  // la barra de gestos tapaba la franja de ayuda
        page.setBackground(new BitmapDrawable(a.getResources(), LoadingView.fondo(Math.max(m.widthPixels, m.heightPixels), Math.min(m.widthPixels, m.heightPixels))));

        LinearLayout top = new LinearLayout(a);
        top.setGravity(Gravity.CENTER_VERTICAL);
        top.setPadding(dp(a, 48), 0, dp(a, 48), 0);
        top.setBackground(degradado(0xFF45454A, 0xFF232327));
        top.addView(texto(a, title, 22, WHITE, true), new LinearLayout.LayoutParams(0, LayoutParams.WRAP_CONTENT, 1));
        top.addView(texto(a, side, 15, GOLD, true));
        page.addView(top, new LinearLayout.LayoutParams(LayoutParams.MATCH_PARENT, dp(a, 40)));
        page.addView(linea(a), new LinearLayout.LayoutParams(LayoutParams.MATCH_PARENT, dp(a, 2)));

        LinearLayout box = new LinearLayout(a);
        box.setOrientation(LinearLayout.VERTICAL);
        box.setPadding(dp(a, 24), dp(a, 12), dp(a, 24), dp(a, 12));
        LinearLayout center = new LinearLayout(a);
        center.setGravity(Gravity.CENTER);
        center.addView(box, new LinearLayout.LayoutParams(Math.min(dp(a, 680), m.widthPixels), LayoutParams.WRAP_CONTENT));
        ScrollView scroll = new ScrollView(a);
        scroll.setFillViewport(true);
        scroll.addView(center);
        page.addView(scroll, new LinearLayout.LayoutParams(LayoutParams.MATCH_PARENT, 0, 1));

        page.addView(linea(a), new LinearLayout.LayoutParams(LayoutParams.MATCH_PARENT, dp(a, 2)));
        TextView bottom = texto(a, help, 14, INK, true);
        bottom.setGravity(Gravity.CENTER);
        bottom.setTag(AYUDA);
        bottom.setBackground(degradado(0xFFDADCDC, 0xFF9DA1A2));
        page.addView(bottom, new LinearLayout.LayoutParams(LayoutParams.MATCH_PARENT, dp(a, 30)));
        a.setContentView(page);
        return box;
    }

    static TextView texto(Activity a, String s, float size, int color, boolean bold) {
        TextView t = new TextView(a);
        t.setText(s);
        t.setTextSize(size);
        t.setTextColor(color);
        t.setTypeface(bold ? FONT : Typeface.create("sans-serif-medium", Typeface.NORMAL));
        if (color == WHITE || color == GOLD) t.setShadowLayer(3, 1, 2, 0xCC000000);
        return t;
    }

    /** Un cuadro: título en una barra azul y el texto sobre plateado. El texto es el segundo hijo. */
    static LinearLayout bloque(Activity a, String title, String body) {
        LinearLayout b = new LinearLayout(a);
        b.setOrientation(LinearLayout.VERTICAL);
        b.setBackground(barra(a, 0xFFF2F2EE, 0xFFC4C6C6));
        b.setPadding(dp(a, 2), dp(a, 2), dp(a, 2), dp(a, 2));
        TextView head = texto(a, title, 15, WHITE, true);
        head.setPadding(dp(a, 14), dp(a, 2), dp(a, 14), dp(a, 2));
        head.setBackground(degradado(0xFF5C86C4, 0xFF24427C));
        b.addView(head, new LinearLayout.LayoutParams(LayoutParams.MATCH_PARENT, LayoutParams.WRAP_CONTENT));
        TextView t = texto(a, body, 16, INK, false);
        t.setPadding(dp(a, 14), dp(a, 7), dp(a, 14), dp(a, 9));
        b.addView(t);
        LinearLayout.LayoutParams p = new LinearLayout.LayoutParams(LayoutParams.MATCH_PARENT, LayoutParams.WRAP_CONTENT);
        p.bottomMargin = dp(a, 12);
        b.setLayoutParams(p);
        return b;
    }

    static GradientDrawable degradado(int top, int bottom) { return new GradientDrawable(GradientDrawable.Orientation.TOP_BOTTOM, new int[] {top, bottom}); }

    static GradientDrawable barra(Activity a, int top, int bottom) {
        GradientDrawable d = degradado(top, bottom);
        d.setCornerRadius(dp(a, 3));
        d.setStroke(dp(a, 2), 0xFF33302E);
        return d;
    }

    /** Placa oscura con filo dorado, para la firma. */
    static GradientDrawable placa(Activity a) {
        GradientDrawable d = degradado(0xFF45454A, 0xFF18181B);
        d.setCornerRadius(dp(a, 24));
        d.setStroke(dp(a, 2), GOLD);
        return d;
    }

    private static View linea(Activity a) {
        View v = new View(a);
        v.setBackground(degradado(GOLD, 0xFF8A6A10));
        return v;
    }

    static View boton(Activity a, String s, boolean main, View.OnClickListener click) {
        TextView t = texto(a, s, 18, INK, true);
        t.setGravity(Gravity.CENTER);
        t.setMinHeight(dp(a, 48));
        int side = dp(a, a.getResources().getConfiguration().screenWidthDp < 700 ? 14 : 24);
        t.setPadding(side, 0, side, 0);
        t.setBackground(fondoBoton(a, main));
        return tocable(a, t, click);
    }

    private static GradientDrawable fondoBoton(Activity a, boolean main) { return main ? barra(a, 0xFFF3D860, 0xFFC79A14) : barra(a, 0xFFE9EAE8, 0xFFA9ADAE); }

    /** Fila: título azul a la izquierda y lo demás sobre plateado, como en las opciones del juego. */
    static LinearLayout fila(Activity a, String title, int titleDp) {
        LinearLayout row = new LinearLayout(a);
        row.setBackground(barra(a, 0xFFF2F2EE, 0xFFC4C6C6));
        row.setPadding(dp(a, 2), dp(a, 2), dp(a, 2), dp(a, 2));
        TextView head = texto(a, title, 17, WHITE, true);
        head.setGravity(Gravity.CENTER_VERTICAL);
        head.setPadding(dp(a, 14), 0, dp(a, 8), 0);
        head.setBackground(degradado(0xFF5C86C4, 0xFF24427C));
        row.addView(head, new LinearLayout.LayoutParams(dp(a, titleDp), LayoutParams.MATCH_PARENT));
        LinearLayout.LayoutParams p = new LinearLayout.LayoutParams(LayoutParams.MATCH_PARENT, LayoutParams.WRAP_CONTENT);
        p.bottomMargin = dp(a, 10);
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

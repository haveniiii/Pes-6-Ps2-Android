package org.ps2recomp.pes6;

import android.app.Activity;
import android.graphics.Typeface;
import android.graphics.drawable.GradientDrawable;
import android.view.Gravity;
import android.view.View;
import android.view.ViewGroup.LayoutParams;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;

/** Piezas de las pantallas propias: el aviso (Aviso) y el primer inicio (IsoActivity). */
final class Estilo {

    static final int GOLD = 0xFFF2B632, INK = 0xFF16181D, WHITE = 0xFFFFFFFF, SOFT = 0xFFC3C8D2;

    private Estilo() {}

    static int dp(Activity a, float v) { return Math.round(v * a.getResources().getDisplayMetrics().density); }

    static LinearLayout pagina(Activity a) {
        LinearLayout box = new LinearLayout(a);
        box.setOrientation(LinearLayout.VERTICAL);
        box.setPadding(dp(a, 48), dp(a, 20), dp(a, 48), dp(a, 20));
        LinearLayout center = new LinearLayout(a);
        center.setGravity(Gravity.CENTER);
        center.addView(box, new LinearLayout.LayoutParams(Math.min(dp(a, 720), a.getResources().getDisplayMetrics().widthPixels), LayoutParams.WRAP_CONTENT));
        ScrollView scroll = new ScrollView(a);
        scroll.setFillViewport(true);
        scroll.setBackgroundColor(INK);
        scroll.addView(center);
        a.setContentView(scroll);
        return box;
    }

    static TextView texto(Activity a, String s, float size, int color, boolean bold) {
        TextView t = new TextView(a);
        t.setText(s);
        t.setTextSize(size);
        t.setTextColor(color);
        if (bold) t.setTypeface(Typeface.DEFAULT, Typeface.BOLD);
        return t;
    }

    static GradientDrawable fondo(int color, int border, int round) {
        GradientDrawable d = new GradientDrawable();
        d.setColor(color);
        d.setCornerRadius(round * 2f);
        d.setStroke(2, border);
        return d;
    }

    static View boton(Activity a, String s, boolean main, View.OnClickListener click) {
        TextView t = texto(a, s, 16, main ? INK : WHITE, true);
        t.setGravity(Gravity.CENTER);
        t.setMinHeight(dp(a, 48));
        t.setPadding(dp(a, 22), 0, dp(a, 22), 0);
        t.setBackground(fondo(main ? GOLD : 0xFF2C303A, main ? GOLD : 0xFF4A505C, dp(a, 4)));
        return tocable(a, t, click);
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

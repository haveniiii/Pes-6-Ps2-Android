package org.ps2recomp.pes6;

import android.graphics.Color;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.view.Gravity;
import android.view.View;
import android.view.ViewGroup;
import android.widget.TextView;

/** El partido online: el mismo juego en otro proceso (android:process), con sus variables como argumentos de SDL_main. */
public class MatchActivity extends Pes6Activity {

    /** ps2x::net::Phase: 0 preparando, 1 jugando, 2 esperando al rival. */
    private static native int nativePhase();

    private final Handler handler = new Handler(Looper.getMainLooper());
    private String rival = "tu rival";

    @Override
    protected String[] getArguments() {
        String[] vars = getIntent().getStringArrayExtra("vars");
        return vars != null ? vars : new String[0];
    }

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        for (String v : getArguments())
            if (v.startsWith("PES6_ONLINE_RIVAL=")) rival = v.substring(v.indexOf('=') + 1);
        TextView curtain = new TextView(this);  // tapa el arranque acelerado
        curtain.setGravity(Gravity.CENTER);
        curtain.setTextColor(Color.WHITE);
        curtain.setTextSize(20);
        addContentView(curtain, new ViewGroup.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));
        handler.post(new Runnable() {
            int shown = -1;

            @Override
            public void run() {
                int phase = 0;
                try { phase = nativePhase(); } catch (UnsatisfiedLinkError e) { /* la biblioteca aún no carga */ }
                if (phase != shown) {
                    shown = phase;
                    curtain.setVisibility(phase == 1 ? View.GONE : View.VISIBLE);
                    curtain.setBackgroundColor(phase == 0 ? Color.BLACK : 0x99000000);
                    curtain.setText(phase == 0 ? "Partido contra " + rival + "\nPreparando..." : "Esperando a " + rival + "...");
                }
                handler.postDelayed(this, 250);
            }
        });
    }

    /** pes6_online_match.cpp: terminó el partido; vuelve al juego que quedó en pausa. */
    public void endMatch() {
        runOnUiThread(() -> {
            finish();
            // El proceso se cierra cuando la pantalla ya no es suya: si muere antes, Android la vuelve a abrir.
            handler.postDelayed(() -> android.os.Process.killProcess(android.os.Process.myPid()), 700);
        });
    }
}

package org.ps2recomp.pes6;

import android.content.Intent;
import android.graphics.Color;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.system.ErrnoException;
import android.system.Os;
import android.util.Log;
import android.view.Gravity;
import android.view.KeyEvent;
import android.view.View;
import android.view.ViewGroup;
import android.widget.TextView;

/** El partido online: el mismo juego en otro proceso (android:process), con sus variables como argumentos de SDL_main. */
public class MatchActivity extends Pes6Activity {

    /** ps2x::net::Phase: 0 preparando, 1 jugando, 2 esperando al rival, 3 el rival configura el partido, 4 cualquiera puede saltar la repetición. */
    private static native int nativePhase();
    /** pes6_online_match.cpp: bits 0-2 1 pausa pedida, 2 en pausa, 3 no te quedan, 4 listo; bit 3 la pediste tú; bits 4-7 cuántas quedan; bits 8+ segundos. */
    private static native int nativeNote();
    private static native int nativeLoaded();  // del arranque, 0 a 100

    private final Handler handler = new Handler(Looper.getMainLooper());
    private String rival = Idioma.t("tu rival", "your opponent");
    private boolean home = true;
    private FinalPartido end;

    @Override
    protected String[] getArguments() {
        String[] vars = getIntent().getStringArrayExtra("vars");
        return vars != null ? vars : new String[0];
    }

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        for (String v : getArguments()) {  // antes de cargar la biblioteca: el nativo lee estas variables una sola vez
            String key = v.substring(0, v.indexOf('=')), value = v.substring(key.length() + 1);
            if (key.equals("PES6_ONLINE_RIVAL")) rival = value;
            if (key.equals("PS2X_NET")) home = value.startsWith("0");
            try { Os.setenv(key, value, true); } catch (ErrnoException e) { Log.e("Pes6Match", key, e); }
        }
        super.onCreate(savedInstanceState);
        LoadingView loading = new LoadingView(this, rival, home);  // tapa el arranque acelerado
        addContentView(loading, new ViewGroup.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));
        TextView curtain = new TextView(this);
        curtain.setGravity(Gravity.CENTER);
        curtain.setTextColor(Color.WHITE);
        curtain.setTextSize(20);
        addContentView(curtain, new ViewGroup.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));
        PauseChip chip = new PauseChip(this);
        addContentView(chip, new ViewGroup.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));
        end = new FinalPartido(this);
        addContentView(end, new ViewGroup.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));
        handler.post(new Runnable() {
            int shown = -1;

            @Override
            public void run() {
                int phase = 0;
                try { phase = nativePhase(); } catch (UnsatisfiedLinkError e) { /* la biblioteca aún no carga */ }
                if (phase == 0 && shown == 0) {
                    try { loading.setLoaded(nativeLoaded()); } catch (UnsatisfiedLinkError e) { /* igual */ }
                }
                if (phase != shown) {
                    shown = phase;
                    loading.setVisibility(phase == 0 ? View.VISIBLE : View.GONE);
                    curtain.setVisibility(phase <= 1 ? View.GONE : View.VISIBLE);
                    curtain.setBackgroundColor(phase == 2 ? 0x99000000 : Color.TRANSPARENT);
                    curtain.setGravity(phase >= 3 ? Gravity.CENTER_HORIZONTAL | Gravity.TOP : Gravity.CENTER);
                    curtain.setPadding(0, phase == 4 ? curtain.getRootView().getHeight() / 8 : 0, 0, 0);  // bajo la barra del visor
                    curtain.setText(phase == 2 ? Idioma.t("Esperando a ", "Waiting for ") + rival + "..." : phase == 3 ? rival + Idioma.t(" elige la configuración", " is choosing the settings") : Idioma.t("START: saltar la repetición", "START: skip the replay"));
                }
                try { chip.show(phase == 1 ? nativeNote() : 0, rival); } catch (UnsatisfiedLinkError e) { /* igual */ }
                handler.postDelayed(this, 250);
            }
        });
    }

    @Override
    public boolean dispatchKeyEvent(KeyEvent e) {  // antes que SDL, que con "atrás" cerraría el partido
        if (e.getKeyCode() == KeyEvent.KEYCODE_BACK && end != null && end.getVisibility() == View.VISIBLE) {
            return e.getAction() != KeyEvent.ACTION_UP || e.isCanceled() || end.atras();
        }
        return super.dispatchKeyEvent(e);
    }

    /** pes6_online_match.cpp: terminó el partido; vuelve al juego que quedó en pausa. */
    public void endMatch() {
        Registros.terminado();
        runOnUiThread(() -> {
            // El juego vive en otra tarea: si se salió a otra app durante el partido, al cerrar esta quedaría el inicio del teléfono.
            if (hasWindowFocus()) startActivity(new Intent(this, Pes6Activity.class));
            finish();
            // El proceso se cierra cuando la pantalla ya no es suya: si muere antes, Android la vuelve a abrir.
            handler.postDelayed(() -> android.os.Process.killProcess(android.os.Process.myPid()), 700);
        });
    }
}

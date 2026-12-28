package org.ps2recomp.pes6;

import android.content.Intent;
import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.ColorMatrix;
import android.graphics.ColorMatrixColorFilter;
import android.graphics.DashPathEffect;
import android.graphics.LinearGradient;
import android.graphics.Matrix;
import android.graphics.Paint;
import android.graphics.Path;
import android.graphics.RadialGradient;
import android.graphics.Rect;
import android.graphics.RectF;
import android.graphics.Shader;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.system.ErrnoException;
import android.system.Os;
import android.util.Log;
import android.view.MotionEvent;
import android.view.View;
import android.view.ViewGroup;
import android.view.WindowManager;

import org.libsdl.app.SDLActivity;

import java.io.BufferedReader;
import java.io.File;
import java.io.FileReader;
import java.io.FileWriter;
import java.util.Locale;

/**
 * SDLActivity con el overlay de controles FLOW, dibujado igual que el esquema Flow de PES6PSP
 * (PES6ANDROIDPORT runtime/android/main.c: ov_flow, shaders OV_FLOW/OV_WELL, pastillas, ov_text).
 *
 * Los toques los procesa host_sdl3.cpp (gestos, stick, Dash); el overlay solo los toma mientras el
 * editor esta abierto o si caen en la rueda de ajustes. El editor (docs/19 §7 de PES6PSP) mueve y
 * cambia de tamano los controles y los guarda en <files>/layout.txt ("pro.<control> x y tamano");
 * la disposicion pasa al nativo con nativeFlowLayout.
 *
 * El estado del partido viene de flowCtxNow() del nativo (nativeFlowCtx/Labels/Masks): docs/controles.md.
 */
public class Pes6Activity extends SDLActivity {

    private static final String TAG = "Pes6Flow";

    // [0]=held, [1]=sticks, [2]=dedos, [3]=activo, [4]=lit, [5]=stick visible, [6..9]=ox,oy,dx,dy, [10]=haptic, [11]=sprint, [12]=menu (cruceta), 2 en un video, [13]=escondidos por un mando
    private static native int[] nativeTouch();
    /** Leyendas FLOW de la situacion actual (kFlowLabel): [sq, cross, cir, tri, L1, R1, L2, R2]; null = simbolo, "" = escondido. */
    private static native String[] nativeFlowLabels();
    /** Muescas de gesto por boton (flow.c TABLE act[UP..RIGHT]): int[6], bits 0..3 = arriba/abajo/izq/der. */
    private static native int[] nativeFlowMasks();
    /** Situacion FLOW actual (flowCtxNow), mismo orden que pes6_flow_context. */
    private static native int nativeFlowCtx();
    /** Disposicion del editor: float[33] = 11 x (x, y, tamano), x < 0 = de fabrica. */
    private static native void nativeFlowLayout(float[] lay);
    // Camara del partido: 0 Normal, 1 Lejana, 2 Muy lejana.
    private static native void nativeCamera(int cam);
    // Correr al borde del stick; apagado, aparece el boton Dash (como rim_run en PES6PSP).
    private static native void nativeEdgeRun(boolean on);
    /** Atlas de las letras (campo de distancia 384x300 de Barlow Condensed SemiBold, OFL). */
    private static native byte[] nativeFlowFont();

    /** Servidor de salas (server/salas.py); PS2X_LOBBY en env.txt lo cambia. */
    private static final String LOBBY = "servidor.example,203.0.113.10:27710";

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        try { Os.setenv("PS2X_LOBBY", LOBBY, false); } catch (ErrnoException e) { Log.e(TAG, "PS2X_LOBBY", e); }
        Registros.abrir(this, this instanceof MatchActivity ? "partido" : "pes6");  // antes de que el nativo vacíe el registro
        try { Os.setenv("PES6_LANG", Idioma.t("es", "en"), true); } catch (ErrnoException e) { Log.e(TAG, "PES6_LANG", e); }
        Acceso.preparar(this);
        Ajustes.aplicar(this);  // antes de cargar la biblioteca: el nativo lee estas variables una sola vez
        super.onCreate(savedInstanceState);
        if (!(this instanceof MatchActivity) && Acceso.inhabilitada(this)) {  // abierta sin pasar por IsoActivity
            startActivity(new Intent(this, IsoActivity.class));
            finish();
            return;
        }
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        OverlayView overlay = new OverlayView(this, getExternalFilesDir(null));
        overlay.setFocusable(false);
        // Interruptor para A/B: si existe el archivo "nooverlay" en la carpeta de la app, no se agrega la vista.
        File off = new File(getExternalFilesDir(null), "nooverlay");
        if (!off.exists()) {
            addContentView(overlay, new ViewGroup.LayoutParams(
                    ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));
        }
        if (!(this instanceof MatchActivity))  // sobre los controles; solo se ve con el menú online abierto
            addContentView(new Multijugador(this), new ViewGroup.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));
    }

    /** SDL pide su propia orientación al crear la ventana, y con el giro bloqueado en el teléfono deja una sola. Vale la del manifiesto. */
    @Override
    public void setOrientationBis(int w, int h, boolean resizable, String hint) {
        setRequestedOrientation(android.content.pm.ActivityInfo.SCREEN_ORIENTATION_SENSOR_LANDSCAPE);
    }

    @Override
    protected void onResume() {
        super.onResume();
        Registros.seguir(this);
    }

    @Override
    protected void onPause() {
        Registros.pausar(this);
        super.onPause();
    }

    /** pes6_online_match.cpp: abre el partido online en su propio proceso; vars = "CLAVE=valor". */
    public boolean startMatch(String[] vars) {
        try {
            startActivity(new Intent(this, MatchActivity.class).putExtra("vars", vars));
            return true;
        } catch (RuntimeException e) {
            Log.e(TAG, "startMatch", e);
            return false;
        }
    }

    // Superficie propia pintada por CPU: como vista normal, cada redibujo ocupaba la GPU ~20 ms y paraba al juego
    // 33 ms o mas (docs/perf/2026-12-19-apuestas-grandes.md). hardwareAccelerated=false no sirve: MIUI lo ignora.
    private static final class OverlayView extends android.view.SurfaceView implements android.view.SurfaceHolder.Callback {
        private static final long SONDA_MS = 33;
        private static final long FADE_MS = 170;   // FLOW_FADE_MS

        // pes6_flow_colour, indexado por la situacion (FC_* de host_sdl3.cpp = pes6_flow_context)
        private static final float[][] COL = {
            {1f, 1f, 1f}, {0.95f, 0.72f, 0.29f}, {0.95f, 0.72f, 0.29f}, {0.95f, 0.72f, 0.29f},
            {0.95f, 0.72f, 0.29f}, {1.00f, 0.48f, 0.42f}, {1.00f, 0.48f, 0.42f}, {0.73f, 0.65f, 1.00f},
            {1.00f, 0.89f, 0.48f}, {1.00f, 0.89f, 0.48f}, {1.00f, 0.89f, 0.48f}, {1.00f, 0.89f, 0.48f},
            {1.00f, 0.89f, 0.48f}, {1.00f, 0.89f, 0.48f}, {0.70f, 0.95f, 0.70f},
        };
        private static final int FC_BALL = 2, FC_REPLAY = 15, FC_SCENE = 16;   // pes6_situation.h

        // PRO_BTN de PES6PSP (= kFlowBtn de host_sdl3.cpp): {desde el borde derecho, desde arriba, radio}
        // en alturas de pantalla (negativo: desde el borde izquierdo). 0..5 = cuadrado, cruz, circulo, triangulo, L1, R1; 6 = Dash;
        // 7 y 8 = SELECT y START (pastillas); 9 y 10 = L2 y R2.
        private static final float[][] BTN = {
            {0.51f, 0.61f, 0.075f}, {0.36f, 0.78f, 0.075f}, {0.20f, 0.61f, 0.068f},
            {0.37f, 0.40f, 0.068f}, {-0.16f, 0.35f, 0.058f}, {0.14f, 0.35f, 0.058f},
            {0.14f, 0.85f, 0.062f}, {}, {}, {-0.16f, 0.205f, 0.058f}, {0.14f, 0.205f, 0.058f},
        };
        // kMenuBtn de host_sdl3.cpp: en los menus, rombo compacto contra el borde.
        private static final float[][] MENU_BTN = {
            {0.330f, 0.640f, 0.056f}, {0.215f, 0.755f, 0.056f}, {0.100f, 0.640f, 0.056f}, {0.215f, 0.525f, 0.056f},
        };
        private float[] btn(int c) { return c < 4 && menu && !editing && lay[c][0] < 0 ? MENU_BTN[c] : BTN[c]; }
        private static final int C_DASH = 6, C_SELECT = 7, C_START = 8, C_L2 = 9, C_R2 = 10, C_COUNT = 11;
        private static final int[] SHOULDER = {4, 5, C_L2, C_R2};
        private static final String[] SH_NAME = {"L1", "R1", "L2", "R2"};
        private static final int[] SH_LABEL = {4, 5, 6, 7};   // columnas de kFlowLabel (host_sdl3.cpp)
        private static final String[] C_NAME = {"square", "cross", "circle", "triangle", "l", "r", "dash", "select", "start", "l2", "r2"};
        private static final int[] MASK = {0x8000, 0x4000, 0x2000, 0x1000, 0x0400, 0x0800, 0x10000, 0x0001, 0x0008, 0x0100, 0x0200};
        private static final int[] SYM = {4, 3, 2, 1, 5, 6};   // gface/gletter del shader
        private static final float STICK_R = 0.20f, SLOW = 0.42f;

        // flow_font.h de PES6PSP
        private static final String FONT_CHARS = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789+";
        private static final float[] FONT_ADV = {0.6486f, 0.6595f, 0.6541f, 0.6757f, 0.6216f, 0.5946f, 0.6595f, 0.6811f,
            0.3189f, 0.6324f, 0.6811f, 0.5946f, 0.7676f, 0.7243f, 0.6649f, 0.6541f, 0.6486f, 0.6595f, 0.6216f, 0.6432f,
            0.6811f, 0.6703f, 0.9514f, 0.6541f, 0.6486f, 0.5784f, 0.6432f, 0.3892f, 0.6054f, 0.6054f, 0.6541f, 0.6108f,
            0.6108f, 0.5568f, 0.6216f, 0.6054f, 0.6270f};
        private static final int FONT_W = 384, FONT_H = 300, FONT_COLS = 8, CELL_W = 48, CELL_H = 60;
        private static final float FONT_CAP = 30.833f;

        private final File dir;
        private final Paint p = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Paint glyph = new Paint(Paint.FILTER_BITMAP_FLAG);
        private final Paint fallback = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Matrix mtx = new Matrix();
        private final Shader unitGlass, unitPress;
        private final Path path = new Path();
        private final RectF rect = new RectF();
        private final Rect src = new Rect();
        private final Handler handler = new Handler(Looper.getMainLooper());
        private android.os.Vibrator vib;
        private int haptic = 0;
        private Bitmap font;
        private boolean fontTried = false;

        private int lit = 0, natCtx = 0;
        private boolean stickOn = false, sprint = false, menu = false, video = false, escondido = false;
        private float stOx = 0.20f, stOy = 0.62f, stDx = 0f, stDy = 0f;
        private final float[] col = {1f, 1f, 1f};
        private boolean nativas = true;
        private String[] nat = null;
        private final String[] was = new String[8];
        private final long[] changed = new long[8];
        private int[] fmask = null;
        private boolean sondeando = false;
        private Object[] dibujado = null;

        // disposicion: x, y en fracciones de la pantalla y tamano; x < 0 = de fabrica
        private final float[][] lay = new float[C_COUNT][3];
        private boolean editing = false;
        private int sel = -1, dragId = -1;
        private float dragDx, dragDy;

        private final Runnable sonda = new Runnable() {
            @Override public void run() {
                if (!sondeando) return;
                leerEstado();
                final float[] want = COL[editing || natCtx < 0 || natCtx >= COL.length ? 0 : natCtx];
                for (int k = 0; k < 3; k++) {   // 0.16 por cuadro de PES6, dos cuadros por sondeo
                    col[k] += (want[k] - col[k]) * 0.3f;
                    if (Math.abs(want[k] - col[k]) < 0.004f) col[k] = want[k];
                }
                long fading = 0;
                final long now = System.currentTimeMillis();
                for (int i = 0; i < 8; i++) if (now - changed[i] < FADE_MS) fading = now;
                // Solo si cambio lo que se dibuja: redibujar siempre costaba ~20 % de un nucleo grande.
                final Object[] v = {natCtx, nat, fmask, lit, stickOn, sprint, stOx, stOy, stDx, stDy,
                                    col[0], col[1], col[2], fading, editing, sel, menu, video, escondido};
                if (!java.util.Arrays.deepEquals(v, dibujado)) {
                    dibujado = v;
                    pintar();
                }
                handler.postDelayed(this, SONDA_MS);
            }
        };

        OverlayView(android.content.Context c, File dir) {
            super(c);
            setZOrderMediaOverlay(true);   // sobre la superficie del juego
            getHolder().setFormat(android.graphics.PixelFormat.TRANSLUCENT);
            getHolder().addCallback(this);
            this.dir = dir;
            vib = (android.os.Vibrator) c.getSystemService(android.content.Context.VIBRATOR_SERVICE);
            setWillNotDraw(false);
            // vidrio ahumado: de (0.105,0.165,0.160) arriba a (0.030,0.070,0.072) abajo, en un circulo unidad
            unitGlass = new LinearGradient(0f, -1f, 0f, 1f, rgb(0.105f, 0.165f, 0.160f), rgb(0.030f, 0.070f, 0.072f),
                    Shader.TileMode.CLAMP);
            unitPress = new RadialGradient(0f, 0f, 1f, 0xD9FFFFFF, 0x73FFFFFF, Shader.TileMode.CLAMP);
            fallback.setTextAlign(Paint.Align.CENTER);
            fallback.setTypeface(android.graphics.Typeface.create("sans-serif-condensed", android.graphics.Typeface.BOLD));
            for (float[] l : lay) l[0] = -1f;
            layoutLoad();
        }

        private static int rgb(float r, float g, float b) {
            return Color.rgb(Math.round(r * 255), Math.round(g * 255), Math.round(b * 255));
        }
        private static int argb(float a, float r, float g, float b) {
            return Color.argb(Math.max(0, Math.min(255, Math.round(a * 255))), Math.round(r * 255), Math.round(g * 255), Math.round(b * 255));
        }

        @Override protected void onAttachedToWindow() {
            super.onAttachedToWindow();
            sondeando = true;
            handler.post(sonda);
        }

        @Override protected void onDetachedFromWindow() {
            sondeando = false;
            handler.removeCallbacks(sonda);
            super.onDetachedFromWindow();
        }

        private void leerEstado() {
            if (!nativas) return;
            try {
                String[] nw = nativeFlowLabels();
                if (nw != null && !java.util.Arrays.equals(nw, nat)) {
                    final long now = System.currentTimeMillis();
                    for (int i = 0; i < nw.length; i++) {
                        final String a = nat != null && i < nat.length ? nat[i] : null, b = i < nw.length ? nw[i] : null;
                        if (a == null ? b != null : !a.equals(b)) { was[i] = a; changed[i] = now; }
                    }
                    nat = nw;
                }
                fmask = nativeFlowMasks();
                natCtx = nativeFlowCtx();
                int[] t = nativeTouch();
                if (t != null && t.length >= 14) {
                    lit = t[4];
                    stickOn = t[5] != 0;
                    sprint = t[11] != 0 || (lit & 0x10000) != 0;   // g_sprinting || LIT_DASH
                    menu = t[12] != 0;
                    video = t[12] == 2;
                    escondido = t[13] != 0;
                    stOx = Float.intBitsToFloat(t[6]);
                    stOy = Float.intBitsToFloat(t[7]);
                    stDx = Float.intBitsToFloat(t[8]);
                    stDy = Float.intBitsToFloat(t[9]);
                    if (t[10] != haptic) {   // gesto con accion: 40 ms a fuerza maxima (Device.vibrate de PES6PSP)
                        haptic = t[10];
                        buzz(40);
                    }
                }
            } catch (Throwable e) {
                nativas = false;
                Log.w(TAG, "nativas FLOW no disponibles: " + e);
            }
        }

        private void buzz(int ms) {
            if (vib == null || !vib.hasVibrator()) return;
            if (android.os.Build.VERSION.SDK_INT >= 26)
                vib.vibrate(android.os.VibrationEffect.createOneShot(ms, 255));
            else
                vib.vibrate(ms);
        }

        // ------------------------------------------------------------------ disposicion (layout.txt)

        private void ctlDefault(int c, float[] out) {
            final float w = Math.max(1, getWidth()), h = Math.max(1, getHeight());
            if (c == C_SELECT || c == C_START) { out[0] = c == C_SELECT ? 0.855f : 0.955f; out[1] = 0.055f; return; }  // arriba a la derecha: lo unico libre en menus, formacion y partido
            final float[] b = btn(c);
            out[0] = b[0] < 0 ? -b[0] * h / w : (w - b[0] * h) / w;
            out[1] = b[1];
        }
        private final float[] tmp = new float[2];
        private float posX(int c) { if (lay[c][0] >= 0) return lay[c][0] * getWidth(); ctlDefault(c, tmp); return tmp[0] * getWidth(); }
        private float posY(int c) { if (lay[c][0] >= 0) return lay[c][1] * getHeight(); ctlDefault(c, tmp); return tmp[1] * getHeight(); }
        private float size(int c) { return lay[c][0] >= 0 ? lay[c][2] : 1f; }
        private float radius(int c) { return btn(c)[2] * getHeight() * size(c); }

        private void layoutLoad() {
            if (dir == null) return;
            try (BufferedReader r = new BufferedReader(new FileReader(new File(dir, "layout.txt")))) {
                for (String s; (s = r.readLine()) != null; ) {
                    final String[] f = s.trim().split("\\s+");
                    if (f.length == 2 && f[0].equals("cam")) { cam = Math.max(0, Math.min(2, Integer.parseInt(f[1]))); continue; }
                    if (f.length == 2 && f[0].equals("edge_run")) { edgeRun = !f[1].equals("0"); continue; }
                    if (f.length != 4) continue;
                    final int dot = f[0].indexOf('.');
                    if (dot >= 0 && !f[0].startsWith("pro.")) continue;   // las disposiciones classic./dpad. de PES6PSP no aplican
                    final String name = f[0].substring(dot + 1);
                    for (int c = 0; c < C_COUNT; c++)
                        if (C_NAME[c].equals(name)) {
                            lay[c][0] = Float.parseFloat(f[1]); lay[c][1] = Float.parseFloat(f[2]); lay[c][2] = Float.parseFloat(f[3]);
                        }
                }
            } catch (Exception e) {
                // sin archivo: todo de fabrica
            }
            layoutPush();
        }

        private void layoutSave() {
            if (dir == null) return;
            try (FileWriter w = new FileWriter(new File(dir, "layout.txt"))) {
                w.write("cam " + cam + "\nedge_run " + (edgeRun ? 1 : 0) + "\n");
                for (int c = 0; c < C_COUNT; c++)
                    if (lay[c][0] >= 0)
                        w.write(String.format(Locale.ROOT, "pro.%s %.4f %.4f %.2f\n", C_NAME[c], lay[c][0], lay[c][1], lay[c][2]));
            } catch (Exception e) {
                Log.w(TAG, "layout.txt: " + e);
            }
            layoutPush();
        }

        private void layoutPush() {
            final float[] v = new float[C_COUNT * 3];
            for (int c = 0; c < C_COUNT; c++) { v[c * 3] = lay[c][0]; v[c * 3 + 1] = lay[c][1]; v[c * 3 + 2] = lay[c][2]; }
            try { nativeFlowLayout(v); } catch (Throwable e) { Log.w(TAG, "nativeFlowLayout: " + e); }
            try { nativeCamera(cam); } catch (Throwable e) { Log.w(TAG, "nativeCamera: " + e); }
            try { nativeEdgeRun(edgeRun); } catch (Throwable e) { Log.w(TAG, "nativeEdgeRun: " + e); }
        }

        // ------------------------------------------------------------------ toques: rueda y editor

        // La rueda de ajustes, entre SELECT y START: abre el editor de controles.
        private float gearX() { return 0.905f * getWidth(); }
        private float gearY() { return 0.055f * getHeight(); }
        private float gearR() { return 0.032f * getHeight(); }

        // Botones del editor, arriba: - + RESTABLECER CAMARA BORDE LISTO. BORDE: correr al borde o con Dash. CAMARA rota la camara del partido
        // (Normal / Lejana / Muy lejana, docs/camara.md) y se guarda en layout.txt ("cam n").
        private static final String[] ED_BTN = {"-", "+", Idioma.t("RESTABLECER", "RESET"), "CAMARA", "BORDE", Idioma.t("LISTO", "DONE")};
        private static final String[] CAM_NAME = {Idioma.t("CAMARA NORMAL", "NORMAL CAMERA"), Idioma.t("CAMARA LEJANA", "FAR CAMERA"),
            Idioma.t("CAMARA MUY LEJANA", "VERY FAR CAMERA")};
        private static final float[] ED_X = {0.135f, 0.20f, 0.30f, 0.49f, 0.70f, 0.86f}, ED_W = {0.035f, 0.035f, 0.10f, 0.115f, 0.115f, 0.07f};
        private static final float ED_Y = 0.15f;  // bajo el marcador, SELECT y START
        // Segunda fila: el permiso de los registros (Registros.java). No en el partido online: el aviso lo taparía.
        private static final float REG_X = 0.49f, REG_Y = 0.25f, REG_W = 0.12f;
        private final boolean online = getContext() instanceof MatchActivity;
        private int cam = 0;
        private boolean edgeRun = true;
        private int edHit(float x, float y) {
            final float h = getHeight(), w = getWidth();
            if (!online && Math.abs(y - REG_Y * h) < 0.045f * h && Math.abs(x - REG_X * w) < REG_W * h * 1.6f) return ED_BTN.length;
            if (Math.abs(y - ED_Y * h) > 0.05f * h) return -1;
            for (int i = 0; i < ED_BTN.length; i++)
                if (Math.abs(x - ED_X[i] * w) < ED_W[i] * h * 1.6f + 0.01f * h) return i;
            return -1;
        }

        private int ctlHit(float x, float y) {
            int best = -1;
            float bestQ = 1.25f;
            for (int c = 0; c < C_COUNT; c++) {
                if (c == C_DASH && edgeRun) continue;
                final float dx = x - posX(c), dy = y - posY(c);
                final float q = c == C_SELECT || c == C_START
                        ? Math.max(Math.abs(dx) / (0.09f * getHeight() * size(c)), Math.abs(dy) / (0.06f * getHeight() * size(c)))
                        : (float) Math.sqrt(dx * dx + dy * dy) / radius(c);
                if (q < bestQ) { bestQ = q; best = c; }
            }
            return best;
        }

        @Override
        public boolean onTouchEvent(MotionEvent e) {
            final int a = e.getActionMasked(), i = e.getActionIndex();
            if (!editing) {   // fuera del editor solo se toma la rueda; lo demas baja a SDL
                final float dx = e.getX() - gearX(), dy = e.getY() - gearY();
                final boolean gear = dx * dx + dy * dy < 1.8f * gearR() * 1.8f * gearR();
                if (a == MotionEvent.ACTION_DOWN) return gear && !video && !escondido;
                // al soltar: bajar el panel del telefono desde ahi abria el editor en pleno partido
                if (a == MotionEvent.ACTION_UP && gear && !video && !escondido) {
                    editing = true;
                    sel = -1;
                    buzz(40);
                    pintar();
                }
                return true;
            }
            final float x = e.getX(i), y = e.getY(i);
            if (a == MotionEvent.ACTION_DOWN || a == MotionEvent.ACTION_POINTER_DOWN) {
                final int b = edHit(x, y);
                if (b >= 0) {
                    if (b == 5) { editing = false; sel = -1; layoutSave(); }
                    else if (b == ED_BTN.length) Registros.ajustes((android.app.Activity) getContext());
                    else if (b == 3) { cam = (cam + 1) % 3; layoutPush(); }
                    else if (b == 4) { edgeRun = !edgeRun; if (sel == C_DASH) sel = -1; layoutPush(); }
                    else if (b == 2) { for (float[] l : lay) l[0] = -1f; sel = -1; }
                    else if (sel >= 0) {
                        materialize(sel);
                        lay[sel][2] = Math.max(0.6f, Math.min(1.8f, lay[sel][2] * (b == 1 ? 1.1f : 1f / 1.1f)));
                    }
                    pintar();
                    return true;
                }
                final int c = ctlHit(x, y);
                if (c >= 0 && dragId < 0) {
                    sel = c;
                    dragId = e.getPointerId(i);
                    dragDx = posX(c) - x;
                    dragDy = posY(c) - y;
                    pintar();
                }
                return true;
            }
            if (a == MotionEvent.ACTION_MOVE && dragId >= 0) {
                final int k = e.findPointerIndex(dragId);
                if (k >= 0 && sel >= 0) {
                    materialize(sel);
                    lay[sel][0] = Math.max(0f, Math.min(1f, (e.getX(k) + dragDx) / getWidth()));
                    lay[sel][1] = Math.max(0f, Math.min(1f, (e.getY(k) + dragDy) / getHeight()));
                    pintar();
                }
                return true;
            }
            if (a == MotionEvent.ACTION_UP || a == MotionEvent.ACTION_CANCEL
                    || (a == MotionEvent.ACTION_POINTER_UP && e.getPointerId(i) == dragId))
                dragId = -1;
            return true;
        }

        private void materialize(int c) {
            if (lay[c][0] >= 0) return;
            ctlDefault(c, tmp);
            lay[c][0] = tmp[0]; lay[c][1] = tmp[1]; lay[c][2] = 1f;
        }

        // ------------------------------------------------------------------ dibujo

        @Override public void surfaceCreated(android.view.SurfaceHolder h) {}
        @Override public void surfaceChanged(android.view.SurfaceHolder h, int f, int w, int alto) { pintar(); }
        @Override public void surfaceDestroyed(android.view.SurfaceHolder h) {}

        @Override protected void onSizeChanged(int w, int h, int ow, int oh) {
            super.onSizeChanged(w, h, ow, oh);
            // 540 lineas, como el juego: a resolucion completa pintar robaba el doble de CPU y cortaba el audio.
            if (h > 540) post(() -> getHolder().setFixedSize(w * 540 / h, 540));
        }

        private void pintar() {
            final Canvas c = getHolder().lockCanvas();
            if (c == null) return;   // sin superficie todavia: surfaceChanged vuelve a pintar
            try {
                c.drawColor(0, android.graphics.PorterDuff.Mode.CLEAR);
                c.scale(c.getWidth() / (float) getWidth(), c.getHeight() / (float) getHeight());
                dibujar(c);
            } finally {
                getHolder().unlockCanvasAndPost(c);
            }
        }

        private void dibujar(Canvas canvas) {
            final float w = getWidth(), h = getHeight();
            if (w <= 0 || h <= 0 || ((video || escondido) && !editing)) return;   // en un video, un toque donde sea lo salta
            if (!fontTried) {
                fontTried = true;
                font = buildFont();
            }
            final int ctx = editing ? 0 : natCtx;
            final long now = System.currentTimeMillis();

            // el pozo en la misma tiza que los botones, tenue hasta que se toca (solo en el partido)
            if (ctx != 0 && ctx != FC_REPLAY && ctx != FC_SCENE && !editing) {
                final float sr = STICK_R * h;
                final float wx = (stickOn ? stOx : 0.20f) * w, wy = (stickOn ? stOy : 0.62f) * h;
                well(canvas, wx, wy, sr, stickOn, ctx == FC_BALL ? SLOW : 0f);
                if (stickOn)
                    button(canvas, wx + stDx * sr, wy + stDy * sr, sr * 0.40f, sprint, 0, null, null, 1f, 0f);
            }

            // en los menus, la cruceta del esquema Cruceta de PES6PSP en el sitio del stick (DPAD_X/Y/ARM)
            if (menu && !editing) {
                final float cx = 0.20f * h, cy = 0.64f * h, arm = 0.115f * h, r = 0.056f * h;
                arrow(canvas, cx, cy - arm, r, 0, (lit & 0x10) != 0);
                arrow(canvas, cx + arm, cy, r, 1, (lit & 0x20) != 0);
                arrow(canvas, cx, cy + arm, r, 2, (lit & 0x40) != 0);
                arrow(canvas, cx - arm, cy, r, 3, (lit & 0x80) != 0);
            }

            final int show = lit | (editing && sel >= 0 ? MASK[sel] : 0);
            for (int i = 0; i < 4; i++) {
                final String lab = ctx == 0 || nat == null || i >= nat.length ? null : nat[i];
                if (lab != null && lab.isEmpty()) continue;   // no sirve en este momento
                int m = 0;
                if (ctx != 0 && fmask != null && i < fmask.length) m = fmask[i];
                if (lab == null) m += 16 * SYM[i];
                final float t = Math.min(1f, (now - changed[i]) / (float) FADE_MS);
                final float cap = 0.0245f * h * size(i);
                button(canvas, posX(i), posY(i), radius(i), (show & MASK[i]) == MASK[i], m,
                        lab, t < 1f && ctx != 0 ? was[i] : null, t, cap);
            }
            for (int k = 0; k < 4; k++) {
                final int c = SHOULDER[k];
                final String lab = ctx == 0 || nat == null ? SH_NAME[k] : nat[SH_LABEL[k]];
                if (lab.isEmpty()) continue;
                button(canvas, posX(c), posY(c), radius(c), (show & MASK[c]) != 0, ctx != 0 && k < 2 && fmask != null ? fmask[4 + k] : 0,
                        lab, null, 1f, (ctx == 0 ? 0.030f : 0.0205f) * h * size(c));
            }
            if (!edgeRun) button(canvas, posX(C_DASH), posY(C_DASH), radius(C_DASH), (show & MASK[C_DASH]) != 0, 0,
                    "Dash", null, 1f, 0.0205f * h * size(C_DASH));
            for (int c = C_SELECT; c <= C_START; c++) {
                final float k = size(c), u = 0.01f * h;
                pill(canvas, posX(c), posY(c), 6.0f * u * k, 2.6f * u * k, c == C_START, (show & MASK[c]) != 0);
            }

            if (editing) editorBar(canvas);
            else gear(canvas);
        }

        // OV_FLOW (shape 14): vidrio ahumado, aro de tiza del color de la jugada, filete, muescas, simbolo o leyenda.
        private void button(Canvas cv, float cx, float cy, float r, boolean pressed, int mask,
                            String label, String old, float t, float cap) {
            final float a = pressed ? 0.86f : 0.52f;
            mtx.setScale(r, r);
            mtx.postTranslate(cx, cy);
            unitGlass.setLocalMatrix(mtx);
            p.setShader(unitGlass);
            p.setStyle(Paint.Style.FILL);
            p.setAlpha(Math.round(a * 255));
            cv.drawCircle(cx, cy, r, p);
            p.setShader(null);
            if (pressed) {   // se llena del color: col*0.72 con 0.85 en el centro y 0.45 en el borde
                unitPress.setLocalMatrix(mtx);
                p.setShader(unitPress);
                p.setColorFilter(new android.graphics.PorterDuffColorFilter(rgb(col[0] * 0.72f, col[1] * 0.72f, col[2] * 0.72f),
                        android.graphics.PorterDuff.Mode.SRC_IN));
                cv.drawCircle(cx, cy, r, p);
                p.setColorFilter(null);
                p.setShader(null);
            }
            p.setStyle(Paint.Style.STROKE);
            p.setStrokeWidth(Math.max(1f, 0.008f * r));
            p.setColor(argb(0.13f * a, 1f, 1f, 1f));
            cv.drawCircle(cx, cy, 0.815f * r, p);
            // aro y muescas: col con 0.32 de blanco arriba y nada abajo
            p.setColor(Color.WHITE);
            p.setShader(new LinearGradient(cx, cy - r, cx, cy + r,
                    rgb(mix(col[0], 1f, 0.32f), mix(col[1], 1f, 0.32f), mix(col[2], 1f, 0.32f)), rgb(col[0], col[1], col[2]),
                    Shader.TileMode.CLAMP));
            p.setStrokeWidth(0.04f * r + 1f);
            cv.drawCircle(cx, cy, 0.925f * r, p);
            p.setStrokeCap(Paint.Cap.ROUND);
            p.setStrokeJoin(Paint.Join.ROUND);
            p.setStrokeWidth(0.048f * r);
            for (int k = 0; k < 4; k++) {
                if ((mask >> k & 1) == 0) continue;
                final float dx = k == 2 ? -1f : k == 3 ? 1f : 0f, dy = k == 0 ? -1f : k == 1 ? 1f : 0f;
                cv.drawLine(cx + dx * 0.74f * r, cy + dy * 0.74f * r, cx + dx * 0.875f * r, cy + dy * 0.875f * r, p);
            }
            final int sym = mask / 16;
            if (sym > 0) {
                symbol(path, sym, cx, cy, 0.66f * r);
                p.setStrokeWidth(0.084f * r);
                cv.drawPath(path, p);
            }
            p.setShader(null);
            p.setStrokeCap(Paint.Cap.BUTT);
            if (label != null && !label.isEmpty() && cap > 0f) {
                if (old != null && !old.isEmpty() && t < 1f) label(cv, cx, cy, cap, r * 1.34f, old, 1f - t);
                label(cv, cx, cy, cap, r * 1.34f, label, t);
            }
        }

        private static float mix(float a, float b, float t) { return a + (b - a) * t; }

        // gface (1 triangulo, 2 circulo, 3 cruz, 4 cuadrado) y gletter (5 L, 6 R) del shader, en unidades de s.
        private static void symbol(Path ph, int sym, float cx, float cy, float s) {
            ph.reset();
            switch (sym) {
                case 1:
                    ph.moveTo(cx, cy - 0.50f * s); ph.lineTo(cx - 0.47f * s, cy + 0.33f * s);
                    ph.lineTo(cx + 0.47f * s, cy + 0.33f * s); ph.close();
                    break;
                case 2: ph.addCircle(cx, cy, 0.44f * s, Path.Direction.CW); break;
                case 3:
                    ph.moveTo(cx - 0.38f * s, cy - 0.38f * s); ph.lineTo(cx + 0.38f * s, cy + 0.38f * s);
                    ph.moveTo(cx - 0.38f * s, cy + 0.38f * s); ph.lineTo(cx + 0.38f * s, cy - 0.38f * s);
                    break;
                case 4: ph.addRect(cx - 0.38f * s, cy - 0.38f * s, cx + 0.38f * s, cy + 0.38f * s, Path.Direction.CW); break;
                case 5:
                    ph.moveTo(cx - 0.17f * s, cy - 0.40f * s); ph.lineTo(cx - 0.17f * s, cy + 0.40f * s);
                    ph.lineTo(cx + 0.23f * s, cy + 0.40f * s);
                    break;
                default:   // R: asta, panza redonda (centro 0.03,-0.20; radio 0.20) y pierna recta
                    ph.moveTo(cx - 0.21f * s, cy + 0.40f * s); ph.lineTo(cx - 0.21f * s, cy - 0.40f * s);
                    ph.lineTo(cx + 0.03f * s, cy - 0.40f * s);
                    ph.arcTo(new RectF(cx - 0.17f * s, cy - 0.40f * s, cx + 0.23f * s, cy), -90f, 180f, false);
                    ph.lineTo(cx - 0.21f * s, cy);
                    ph.moveTo(cx + 0.03f * s, cy); ph.lineTo(cx + 0.24f * s, cy + 0.40f * s);
                    break;
            }
        }

        // OV_WELL (shape 16): zona de Dash teñida, borde, limite punteado, Low-speed (con balon) y las 8 direcciones.
        private void well(Canvas cv, float cx, float cy, float sr, boolean on, float slow) {
            final float pr = on ? 1f : 0f;
            p.setShader(null);
            p.setStyle(Paint.Style.FILL);
            p.setColor(argb(mix(0.07f, 0.26f, pr), 0.030f, 0.070f, 0.072f));
            cv.drawCircle(cx, cy, (edgeRun ? 0.80f : 1f) * sr, p);
            p.setStyle(Paint.Style.STROKE);
            p.setStrokeWidth(0.20f * sr);
            p.setColor(argb(mix(0.10f, 0.34f, pr), mix(0.030f, col[0], 0.7f), mix(0.070f, col[1], 0.7f), mix(0.072f, col[2], 0.7f)));
            if (edgeRun) cv.drawCircle(cx, cy, 0.90f * sr, p);
            p.setStrokeWidth(0.024f * sr);
            p.setColor(argb(mix(0.34f, 0.95f, pr), col[0], col[1], col[2]));
            cv.drawCircle(cx, cy, 0.975f * sr, p);
            if (edgeRun) dashed(cv, cx, cy, 0.80f * sr, 0.014f * sr, argb(mix(0.16f, 0.62f, pr), 1f, 1f, 1f));
            if (slow > 0f) dashed(cv, cx, cy, slow * sr, 0.012f * sr, argb(mix(0.10f, 0.44f, pr), 1f, 1f, 1f));
            p.setStrokeWidth(0.024f * sr);
            p.setStrokeCap(Paint.Cap.ROUND);
            p.setColor(argb(mix(0.26f, 0.85f, pr), 1f, 1f, 1f));
            for (int k = 0; k < 8; k++) {
                final float ca = (float) Math.cos(k * Math.PI / 4), sa = (float) Math.sin(k * Math.PI / 4);
                cv.drawLine(cx + ca * 0.86f * sr, cy + sa * 0.86f * sr, cx + ca * 0.955f * sr, cy + sa * 0.955f * sr, p);
            }
            p.setStrokeCap(Paint.Cap.BUTT);
        }

        // 36 trazos por vuelta, encendidos el 58 %: step(0.42, fract(ang * 36 / 2pi)).
        private void dashed(Canvas cv, float cx, float cy, float r, float sw, int color) {
            final float seg = (float) (2 * Math.PI * r / 36);
            p.setPathEffect(new DashPathEffect(new float[]{0.58f * seg, 0.42f * seg}, 0.58f * seg));
            p.setStrokeWidth(sw);
            p.setColor(color);
            cv.drawCircle(cx, cy, r, p);
            p.setPathEffect(null);
        }

        // Pastillas SELECT (shape 7) y START (shape 8): cuerpo oscuro, borde blanco y el glifo en gris.
        private void pill(Canvas cv, float cx, float cy, float hw, float hh, boolean start, boolean pressed) {
            final float pr = pressed ? 1f : 0f;
            p.setShader(null);
            p.setStyle(Paint.Style.FILL);
            p.setColor(argb(mix(0.30f, 0.50f, pr), mix(0.04f, 0.92f, pr * 0.55f), mix(0.05f, 0.92f, pr * 0.55f), mix(0.07f, 0.92f, pr * 0.55f)));
            rect.set(cx - hw, cy - hh, cx + hw, cy + hh);
            cv.drawRoundRect(rect, hh, hh, p);
            p.setStyle(Paint.Style.STROKE);
            p.setStrokeWidth(0.06f * hh + 1f);
            p.setColor(argb(0.55f, 1f, 1f, 1f));
            final float in = 0.075f * hh;
            rect.set(cx - hw + in, cy - hh + in, cx + hw - in, cy + hh - in);
            cv.drawRoundRect(rect, hh - in, hh - in, p);
            p.setStrokeWidth(0.12f * hh);
            p.setStrokeJoin(Paint.Join.ROUND);
            p.setColor(argb(0.95f, 0.9f, 0.9f, 0.9f));
            path.reset();
            if (start) {
                path.moveTo(cx - 0.35f * hh, cy - 0.40f * hh); path.lineTo(cx + 0.45f * hh, cy);
                path.lineTo(cx - 0.35f * hh, cy + 0.40f * hh); path.close();
            } else {
                path.addRect(cx - 0.55f * hh, cy - 0.20f * hh, cx + 0.55f * hh, cy + 0.20f * hh, Path.Direction.CW);
            }
            cv.drawPath(path, p);
        }

        // OV_ARROW (shape 11): disco oscuro, borde blanco y el triangulo vuelto a su direccion (0 arriba .. 3 izquierda).
        private void arrow(Canvas cv, float cx, float cy, float r, int dir, boolean pressed) {
            final float pr = pressed ? 1f : 0f;
            p.setShader(null);
            p.setStyle(Paint.Style.FILL);
            p.setColor(argb(mix(0.30f, 0.50f, pr), mix(0.04f, 0.92f, pr * 0.55f), mix(0.05f, 0.92f, pr * 0.55f), mix(0.07f, 0.92f, pr * 0.55f)));
            cv.drawCircle(cx, cy, r, p);
            p.setStyle(Paint.Style.STROKE);
            p.setStrokeWidth(0.06f * r + 1f);
            p.setColor(argb(0.55f, 1f, 1f, 1f));
            cv.drawCircle(cx, cy, 0.925f * r, p);
            p.setStrokeWidth(0.14f * r);
            p.setStrokeJoin(Paint.Join.ROUND);
            p.setColor(argb(0.95f, 0.92f, 0.92f, 0.92f));
            path.reset();
            path.moveTo(0f, -0.42f * r); path.lineTo(-0.40f * r, 0.22f * r); path.lineTo(0.40f * r, 0.22f * r); path.close();
            mtx.setRotate(90f * dir);
            mtx.postTranslate(cx, cy);
            path.transform(mtx);
            cv.drawPath(path, p);
        }

        private void gear(Canvas cv) {
            final float x = gearX(), y = gearY(), r = gearR();
            p.setShader(null);
            p.setStyle(Paint.Style.FILL);
            p.setColor(argb(0.30f, 0.030f, 0.070f, 0.072f));
            cv.drawCircle(x, y, r, p);
            p.setStyle(Paint.Style.STROKE);
            p.setColor(argb(0.45f, 1f, 1f, 1f));
            p.setStrokeWidth(0.10f * r);
            cv.drawCircle(x, y, 0.36f * r, p);
            p.setStrokeWidth(0.16f * r);
            for (int k = 0; k < 8; k++) {
                final float ca = (float) Math.cos(k * Math.PI / 4), sa = (float) Math.sin(k * Math.PI / 4);
                cv.drawLine(x + ca * 0.52f * r, y + sa * 0.52f * r, x + ca * 0.78f * r, y + sa * 0.78f * r, p);
            }
        }

        private void editorBar(Canvas cv) {
            final float h = getHeight(), w = getWidth();
            for (int i = 0; i < ED_BTN.length + (online ? 0 : 1); i++) {
                final boolean reg = i == ED_BTN.length;
                final float hw = (reg ? REG_W : ED_W[i]) * h * 1.6f, hh = 0.035f * h, x = (reg ? REG_X : ED_X[i]) * w, y = (reg ? REG_Y : ED_Y) * h;
                p.setShader(null);
                p.setStyle(Paint.Style.FILL);
                p.setColor(argb(0.62f, 0.030f, 0.070f, 0.072f));
                rect.set(x - hw, y - hh, x + hw, y + hh);
                cv.drawRoundRect(rect, hh, hh, p);
                p.setStyle(Paint.Style.STROKE);
                p.setStrokeWidth(0.05f * hh + 1f);
                p.setColor(argb(0.9f, 1f, 1f, 1f));
                cv.drawRoundRect(rect, hh, hh, p);
                if (i < 2) {   // - y +: la fuente de FLOW solo trae '+'
                    p.setStrokeWidth(0.14f * hh);
                    cv.drawLine(x - 0.45f * hh, y, x + 0.45f * hh, y, p);
                    if (i == 1) cv.drawLine(x, y - 0.45f * hh, x, y + 0.45f * hh, p);
                } else {
                    label(cv, x, y, 0.024f * h, hw * 1.8f, i == 3 ? CAM_NAME[cam] : i == 4 ? (edgeRun ? Idioma.t("CORRER AL BORDE", "RUN AT EDGE") : Idioma.t("CORRER CON DASH", "RUN WITH DASH")) : reg ? Idioma.t("REGISTROS", "LOGS") : ED_BTN[i], 1f);
                }
            }
        }

        // ------------------------------------------------------------------ letras (ov_text de PES6PSP)

        private Bitmap buildFont() {
            try {
                final byte[] a = nativeFlowFont();
                if (a == null || a.length != FONT_W * FONT_H) return null;
                final int[] px = new int[a.length];
                for (int i = 0; i < a.length; i++) px[i] = (a[i] & 0xFF) << 24 | 0xFFFFFF;
                return Bitmap.createBitmap(px, FONT_W, FONT_H, Bitmap.Config.ARGB_8888);
            } catch (Throwable e) {
                Log.w(TAG, "nativeFlowFont: " + e);
                return null;
            }
        }

        // Dos renglones a +-0.62 cap; uno solo, a 1.14 cap.
        private void label(Canvas cv, float x, float y, float cap, float max, String s, float alpha) {
            final int nl = s.indexOf('\n');
            if (nl >= 0) {
                text(cv, x, y - cap * 0.62f, cap, max, s.substring(0, nl), alpha);
                text(cv, x, y + cap * 0.62f, cap, max, s.substring(nl + 1), alpha);
            } else {
                text(cv, x, y, cap * 1.14f, max, s, alpha);
            }
        }

        // Un renglon en mayusculas centrado en (cx, cy), de `cap` pixeles de alto y no mas ancho que `max`.
        private void text(Canvas cv, float cx, float cy, float cap, float max, String s, float alpha) {
            s = s.toUpperCase(Locale.ROOT);
            final int n = Math.min(24, s.length());
            final int[] g = new int[n];
            float width = 0;
            for (int i = 0; i < n; i++) {
                g[i] = FONT_CHARS.indexOf(s.charAt(i));
                width += g[i] >= 0 ? FONT_ADV[g[i]] : 0.26f;
            }
            width += 0.05f * (n > 0 ? n - 1 : 0);
            if (width * cap > max) cap = max / width;
            if (font == null) {   // sin el atlas: la condensada del sistema
                fallback.setTextSize(cap * 1.4f);
                fallback.setColor(argb(0.97f * alpha, 1f, 1f, 1f));
                cv.drawText(s, cx, cy + cap * 0.5f, fallback);
                return;
            }
            final float sc = cap / FONT_CAP, hw = CELL_W * sc / 2, hh = CELL_H * sc / 2;
            // ink = smoothstep(0.5 - e, 0.5 + e, d), e = max(fwidth(d) * 0.7, 0.012); una unidad del atlas = 0.1 de d
            final float e = Math.max(0.07f / sc, 0.012f), k = 1f / (2f * e);
            final int save = alpha < 0.999f ? cv.saveLayerAlpha(null, Math.round(alpha * 255)) : -1;
            for (int pass = 0; pass < 2; pass++) {
                final ColorMatrix cm;
                if (pass == 0)   // sombra: smoothstep(0.26, 0.5, d) * 0.55 en negro
                    cm = new ColorMatrix(new float[]{0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
                                                     0, 0, 0, 0.55f / 0.24f, -255f * 0.55f * 0.26f / 0.24f});
                else
                    cm = new ColorMatrix(new float[]{0, 0, 0, 0, 0.97f * 255, 0, 0, 0, 0, 0.97f * 255, 0, 0, 0, 0, 0.97f * 255,
                                                     0, 0, 0, k, 255f * (0.5f - 0.5f * k)});
                glyph.setColorFilter(new ColorMatrixColorFilter(cm));
                float x = cx - width * cap / 2;
                for (int i = 0; i < n; i++) {
                    final float adv = (g[i] >= 0 ? FONT_ADV[g[i]] : 0.26f) * cap;
                    if (g[i] >= 0) {
                        final int gx = g[i] % FONT_COLS * CELL_W, gy = g[i] / FONT_COLS * CELL_H;
                        src.set(gx, gy, gx + CELL_W, gy + CELL_H);
                        final float mx = x + adv / 2;
                        rect.set(mx - hw, cy - hh, mx + hw, cy + hh);
                        cv.drawBitmap(font, src, rect, glyph);
                    }
                    x += adv + 0.05f * cap;
                }
            }
            if (save >= 0) cv.restoreToCount(save);
        }
    }
}

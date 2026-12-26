package org.ps2recomp.pes6;

import android.app.Activity;
import android.content.Intent;
import android.net.Uri;
import android.os.Bundle;
import android.view.Gravity;
import android.view.WindowManager;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.TextView;

import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;

/** Entrada de la app: si falta el ISO, se copia el que trae la APK (PES6_ISO en tools/android_apk.sh) o se elige con el selector de Android y se copia a la carpeta de la app; si está, abre el juego. */
public class IsoActivity extends Activity {

    private static final int PICK = 1;
    private static final String DENTRO = "pes6.iso";
    private static final long LIBRE = 7L << 29;  // la copia y la carpeta extraída: 3,5 GB
    private static final long MIN_BYTES = 1L << 30;  // el disco de PES6 pesa 1,6 GB: descarta de entrada un archivo equivocado

    private TextView text;
    private Button button;
    private volatile boolean closed;

    @Override
    protected void onCreate(Bundle state) {
        super.onCreate(state);
        Acceso.entrar(this, () -> Aviso.mostrar(this, this::empezar));
    }

    private void empezar() {
        File dir = getExternalFilesDir(null);
        String[] isos = dir == null ? null : dir.list((d, name) -> name.toLowerCase(java.util.Locale.ROOT).endsWith(".iso"));
        if (isos != null && isos.length > 0) { play(); return; }
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        LinearLayout box = new LinearLayout(this);
        box.setOrientation(LinearLayout.VERTICAL);
        box.setGravity(Gravity.CENTER);
        text = new TextView(this);
        text.setGravity(Gravity.CENTER);
        text.setTextSize(20);
        text.setPadding(48, 0, 48, 48);
        text.setText(Idioma.t("Elige la ISO de PES6 de PS2.\nSe copia una sola vez y necesita unos 4 GB libres.",
                "Choose your PS2 PES6 ISO.\nIt is copied only once and needs about 4 GB free."));
        TextView credits = new TextView(this);  // lo pide la licencia de las letras: recomp/fonts
        credits.setGravity(Gravity.CENTER);
        credits.setPadding(48, 48, 48, 0);
        credits.setText(Idioma.HD_TEXT);
        button = new Button(this);
        button.setText(Idioma.t("Elegir ISO", "Choose ISO"));
        button.setOnClickListener(v -> startActivityForResult(
                new Intent(Intent.ACTION_OPEN_DOCUMENT).addCategory(Intent.CATEGORY_OPENABLE).setType("*/*"), PICK));
        box.addView(text);
        box.addView(button, new LinearLayout.LayoutParams(LinearLayout.LayoutParams.WRAP_CONTENT, LinearLayout.LayoutParams.WRAP_CONTENT));
        box.addView(credits);
        setContentView(box);
        if (!trae()) return;
        button.setText(Idioma.t("Reintentar", "Try again"));
        button.setOnClickListener(v -> preparar());
        preparar();
    }

    private boolean trae() {
        try (InputStream in = getAssets().open(DENTRO, android.content.res.AssetManager.ACCESS_STREAMING)) { return true; } catch (IOException e) { return false; }
    }

    private void preparar() {
        File dir = getExternalFilesDir(null);
        if (dir == null || dir.getUsableSpace() < LIBRE) {
            show(Idioma.t("Falta espacio libre: se necesitan 3,5 GB.", "Not enough free space: 3.5 GB are needed."), true);
            return;
        }
        show(Idioma.t("Preparando el juego. Solo pasa la primera vez.", "Setting up the game. This only happens once."), false);
        new Thread(() -> copy(null)).start();
    }

    @Override
    protected void onActivityResult(int request, int result, Intent data) {
        if (request != PICK || result != RESULT_OK || data == null || data.getData() == null) return;
        button.setEnabled(false);
        Uri uri = data.getData();
        new Thread(() -> copy(uri)).start();
    }

    @Override
    protected void onDestroy() {
        closed = true;
        super.onDestroy();
    }

    private void copy(Uri uri) {
        File dir = getExternalFilesDir(null), part = new File(dir, "pes6.part");  // sin .iso hasta estar completo
        try (InputStream in = uri == null ? getAssets().open(DENTRO, android.content.res.AssetManager.ACCESS_STREAMING)
                : getContentResolver().openInputStream(uri); FileOutputStream out = new FileOutputStream(part)) {
            if (in == null) throw new IOException(Idioma.t("no se pudo abrir el archivo", "the file could not be opened"));
            byte[] buffer = new byte[1 << 20];
            long done = 0;
            for (int n; (n = in.read(buffer)) > 0; ) {
                if (closed) throw new IOException(Idioma.t("copia cancelada", "copy cancelled"));
                out.write(buffer, 0, n);
                long before = done >> 24;
                done += n;
                if (done >> 24 != before) show(Idioma.t("Copiando la ISO: ", "Copying the ISO: ") + (done >> 20) + " MB\n" + Idioma.t("No cierres la app.", "Do not close the app."), false);
            }
            if (done < MIN_BYTES) throw new IOException(Idioma.t("ese archivo no es la ISO de PES6", "that file is not the PES6 ISO"));
            out.getFD().sync();
        } catch (IOException | SecurityException e) {
            part.delete();
            show(Idioma.t("No se pudo copiar: ", "Could not copy: ") + e.getMessage(), true);
            return;
        }
        if (!part.renameTo(new File(dir, "pes6.iso"))) { show(Idioma.t("No se pudo guardar la ISO.", "The ISO could not be saved."), true); return; }
        runOnUiThread(() -> { if (!closed) play(); });
    }

    private void show(String message, boolean retry) {
        runOnUiThread(() -> { text.setText(message); button.setEnabled(retry); });
    }

    private void play() {
        Registros.preguntar(this, () -> {
            startActivity(new Intent(this, Pes6Activity.class));
            finish();
        });
    }
}

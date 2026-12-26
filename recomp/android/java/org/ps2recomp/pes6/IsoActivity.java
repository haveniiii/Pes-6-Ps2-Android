package org.ps2recomp.pes6;

import android.app.Activity;
import android.content.ActivityNotFoundException;
import android.content.Intent;
import android.content.res.ColorStateList;
import android.net.Uri;
import android.os.Bundle;
import android.os.ParcelFileDescriptor;
import android.view.View;
import android.view.ViewGroup.LayoutParams;
import android.view.WindowManager;
import android.widget.LinearLayout;
import android.widget.ProgressBar;
import android.widget.TextView;

import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;

/**
 * Entrada de la app. La primera vez pide la copia del juego con un solo botón, revisa que sea la correcta y que haya espacio, y la
 * copia a la carpeta de la app; desde ahí abre directo. La app no trae el juego ni dice de dónde sacarlo.
 */
public class IsoActivity extends Activity {

    private static final int PICK = 1;
    private static final long MIN_BYTES = 1L << 30, MARGEN = 300L << 20;

    /** Un problema que se le explica a la persona tal cual. */
    private static final class Problema extends IOException {
        Problema(String s) { super(s); }
    }

    private TextView text;
    private View button;
    private ProgressBar bar;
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
        LinearLayout box = Estilo.pagina(this);
        box.addView(Estilo.texto(this, Idioma.t("Falta tu copia del juego", "Your copy of the game is needed"), 24, Estilo.WHITE, true));
        text = Estilo.texto(this, Idioma.t(
                "Elige el archivo de tu PES6 de PS2 que está en este teléfono. Termina en .iso\n\nSe hace una sola vez. Después, la app abre directo.",
                "Choose the file of your PS2 PES6 on this phone. It ends in .iso\n\nYou only do this once. After that, the app opens straight away."), 16, Estilo.WHITE, false);
        text.setPadding(0, Estilo.dp(this, 12), 0, Estilo.dp(this, 18));
        box.addView(text);
        bar = new ProgressBar(this, null, android.R.attr.progressBarStyleHorizontal);
        bar.setProgressTintList(ColorStateList.valueOf(Estilo.GOLD));
        bar.setVisibility(View.GONE);
        box.addView(bar, new LinearLayout.LayoutParams(LayoutParams.MATCH_PARENT, Estilo.dp(this, 16)));
        button = Estilo.boton(this, Idioma.t("ELEGIR MI COPIA", "CHOOSE MY COPY"), true, v -> elegir());
        box.addView(button);
        TextView credits = Estilo.texto(this, Idioma.HD_TEXT, 11, Estilo.SOFT, false);
        credits.setPadding(0, Estilo.dp(this, 18), 0, 0);
        box.addView(credits);
    }

    private void elegir() {
        try {
            startActivityForResult(new Intent(Intent.ACTION_OPEN_DOCUMENT).addCategory(Intent.CATEGORY_OPENABLE).setType("*/*"), PICK);
        } catch (ActivityNotFoundException e) {
            problema(Idioma.t("Este teléfono no tiene una app de archivos.", "This phone has no files app."));
        }
    }

    @Override
    protected void onActivityResult(int request, int result, Intent data) {
        if (request != PICK || result != RESULT_OK || data == null || data.getData() == null || button == null) return;
        button.setVisibility(View.GONE);
        text.setText(Idioma.t("Revisando el archivo...", "Checking the file..."));
        Uri uri = data.getData();
        new Thread(() -> copiar(uri)).start();
    }

    @Override
    protected void onDestroy() {
        closed = true;
        super.onDestroy();
    }

    private long largo(Uri uri) {
        try (ParcelFileDescriptor f = getContentResolver().openFileDescriptor(uri, "r")) { return f == null ? -1 : f.getStatSize(); } catch (IOException | RuntimeException e) { return -1; }
    }

    private static String motivo(Disco.Tipo t) {
        switch (t) {
        case COMPRIMIDO: return Idioma.t("Ese archivo está comprimido. Descomprímelo y elige el que termina en .iso",
                "That file is compressed. Extract it and choose the one ending in .iso");
        case OTRO_DISCO: return Idioma.t("Ese disco no es el que usa esta app. Tiene que ser el PES6 europeo de PS2 (SLES-54203).",
                "That disc is not the one this app uses. It must be the European PS2 PES6 (SLES-54203).");
        default: return Idioma.t("Ese archivo no es un disco de PS2. Elige el que termina en .iso", "That file is not a PS2 disc. Choose the one ending in .iso");
        }
    }

    private void copiar(Uri uri) {
        File dir = getExternalFilesDir(null), part = new File(dir, "pes6.part");  // sin .iso hasta estar completo
        try (InputStream in = getContentResolver().openInputStream(uri)) {
            if (in == null || dir == null) throw new Problema(Idioma.t("No se pudo abrir ese archivo.", "That file could not be opened."));
            byte[] head = new byte[Disco.CABEZA];
            int n = 0;
            for (int r; n < head.length && (r = in.read(head, n, head.length - n)) > 0; ) n += r;
            Disco.Tipo type = Disco.revisar(head, n);
            if (type != Disco.Tipo.CORRECTO) throw new Problema(motivo(type));
            long total = largo(uri);
            if (total >= 0 && total < MIN_BYTES) throw new Problema(incompleto());
            part.delete();
            long need = 2 * Math.max(total, MIN_BYTES) + MARGEN, free = dir.getUsableSpace();  // la copia y la carpeta extraída
            if (free < need) {
                String gb = String.format("%.1f GB", (need - free) / 1e9);
                throw new Problema(Idioma.t("Falta espacio en el teléfono. Libera " + gb + " y prueba de nuevo.", "Not enough space on the phone. Free up " + gb + " and try again."));
            }
            try (FileOutputStream out = new FileOutputStream(part)) {
                out.write(head, 0, n);
                byte[] buffer = new byte[1 << 20];
                long done = n;
                avance(done, total);
                for (int r; (r = in.read(buffer)) > 0; ) {
                    if (closed) throw new IOException("cerrada");
                    out.write(buffer, 0, r);
                    long before = done >> 24;
                    done += r;
                    if (done >> 24 != before) avance(done, total);
                }
                if (done < MIN_BYTES || total >= 0 && done != total) throw new Problema(incompleto());
                out.getFD().sync();
            }
        } catch (Problema e) {
            part.delete();
            problema(e.getMessage());
            return;
        } catch (IOException | RuntimeException e) {
            part.delete();
            problema(Idioma.t("No se pudo copiar el archivo. Prueba de nuevo.", "The file could not be copied. Try again."));
            return;
        }
        if (!part.renameTo(new File(dir, "pes6.iso"))) { problema(Idioma.t("No se pudo guardar la copia.", "The copy could not be saved.")); return; }
        runOnUiThread(() -> { if (!closed) play(); });
    }

    private static String incompleto() {
        return Idioma.t("Ese archivo está incompleto. Vuelve a pasarlo al teléfono.", "That file is incomplete. Transfer it to the phone again.");
    }

    private void avance(long done, long total) {
        runOnUiThread(() -> {
            bar.setVisibility(View.VISIBLE);
            bar.setIndeterminate(total <= 0);
            bar.setMax(1000);
            if (total > 0) bar.setProgress((int) (done * 1000 / total));
            text.setText(Idioma.t("Copia correcta. Guardándola en la app", "Correct copy. Saving it in the app") + (total > 0 ? ": " + done * 100 / total + " %" : "...")
                    + "\n\n" + Idioma.t("No cierres la app.", "Do not close the app."));
        });
    }

    private void problema(String message) {
        runOnUiThread(() -> {
            if (closed) return;
            bar.setVisibility(View.GONE);
            text.setText(message);
            button.setVisibility(View.VISIBLE);
        });
    }

    private void play() {
        Registros.preguntar(this, () -> {
            startActivity(new Intent(this, Pes6Activity.class));
            finish();
        });
    }
}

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
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.nio.ByteBuffer;
import java.nio.channels.FileChannel;

/**
 * Entrada de la app. La primera vez pide la copia del juego con un solo botón, revisa que sea la correcta y que haya espacio, y la
 * copia a la carpeta de la app; desde ahí abre directo. La app no trae el juego ni dice de dónde sacarlo; solo la APK PERSONAL, que no
 * se comparte, lo lleva dentro (Dentro.java), con el mod, y prepara los dos sola.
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
    private Runnable atras;

    /** A dónde lleva el botón atrás del teléfono; null: sale de la app. */
    static void atras(Activity a, Runnable r) { if (a instanceof IsoActivity) ((IsoActivity) a).atras = r; }

    @Override
    public void onBackPressed() {
        if (atras != null) atras.run(); else super.onBackPressed();
    }

    @Override
    protected void onCreate(Bundle state) {
        super.onCreate(state);
        Comentarios.alAbrir(this);
        Acceso.entrar(this, () -> Aviso.mostrar(this, this::empezar));
    }

    private void empezar() {
        atras = null;
        File dir = getExternalFilesDir(null);
        String[] isos = dir == null ? null : dir.list((d, name) -> name.toLowerCase(java.util.Locale.ROOT).endsWith(".iso"));
        if (isos != null && isos.length > 0) { jugar(); return; }
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        LinearLayout box = Estilo.pagina(this, Idioma.t("Primer inicio", "First start"), "",
                Idioma.t("Se hace una sola vez. Después, la app abre directo.", "You only do this once. After that, the app opens straight away."));
        LinearLayout panel = Estilo.bloque(this, Idioma.t("Falta tu copia del juego", "Your copy of the game is needed"), Idioma.t(
                "Elige el archivo de tu PES6 de PS2 que está en este teléfono. Termina en .iso\nSolo sirve el disco " + Disco.CODIGO + ", sin modificar.",
                "Choose the file of your PS2 PES6 on this phone. It ends in .iso\nOnly the unmodified " + Disco.CODIGO + " disc works."));
        text = (TextView) panel.getChildAt(1);
        box.addView(panel);
        bar = new ProgressBar(this, null, android.R.attr.progressBarStyleHorizontal);
        bar.setProgressTintList(ColorStateList.valueOf(Estilo.GOLD));
        bar.setVisibility(View.GONE);
        box.addView(bar, new LinearLayout.LayoutParams(LayoutParams.MATCH_PARENT, Estilo.dp(this, 16)));
        button = Estilo.boton(this, Idioma.t("Elegir mi copia", "Choose my copy"), true, v -> elegir());
        box.addView(button);
        if (Dentro.hay(getPackageCodePath(), Dentro.ISO)) preparar();
    }

    private void preparar() {
        ((TextView) button).setText(Idioma.t("Reintentar", "Try again"));
        button.setOnClickListener(v -> preparar());
        button.setVisibility(View.GONE);
        text.setText(Idioma.t("Preparando el juego...", "Setting up the game..."));
        new Thread(() -> copiar(null)).start();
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

    private static String motivo(Disco d) {
        String need = Idioma.t("Se necesita el " + Disco.CODIGO + ".", Disco.CODIGO + " is needed.");
        switch (d.tipo) {
        case COMPRIMIDO: return Idioma.t("Ese archivo está comprimido. Descomprímelo y elige el que termina en .iso",
                "That file is compressed. Extract it and choose the one ending in .iso");
        case OTRO_CODIGO: return Idioma.t("Ese disco es el " + d.codigo + ". ", "That disc is " + d.codigo + ". ") + need;
        case MODIFICADO: return Idioma.t("Ese disco es el " + d.codigo + ", pero está modificado o dañado. Se necesita el original.",
                "That disc is " + d.codigo + ", but it is modified or damaged. The original is needed.");
        case OTRO_DISCO: return Idioma.t("Ese disco no es PES6 de PS2. ", "That disc is not PS2 PES6. ") + need;
        default: return Idioma.t("Ese archivo no es un disco de PS2. Elige el que termina en .iso", "That file is not a PS2 disc. Choose the one ending in .iso");
        }
    }

    private static Disco revisar(FileChannel c) throws IOException {
        return Disco.revisar((at, b, n) -> {
            ByteBuffer to = ByteBuffer.wrap(b, 0, n);
            while (to.hasRemaining() && c.read(to, at + to.position()) > 0) { /* sigue */ }
            return to.position();
        });
    }

    /** null: el archivo no permite saltar (una nube, por ejemplo); se revisa después de copiarlo. */
    private Disco revisar(Uri uri) {
        try (ParcelFileDescriptor f = getContentResolver().openFileDescriptor(uri, "r")) {
            if (f == null || f.getStatSize() <= 0) return null;
            try (FileInputStream in = new FileInputStream(f.getFileDescriptor())) { return revisar(in.getChannel()); }
        } catch (IOException | RuntimeException e) { return null; }
    }

    private void copiar(Uri uri) {
        File dir = getExternalFilesDir(null), part = new File(dir, "pes6.part");  // sin .iso hasta estar completo
        try (Dentro own = uri == null ? Dentro.abrir(getPackageCodePath(), Dentro.ISO) : null;
             InputStream in = own != null ? own.in : getContentResolver().openInputStream(uri)) {
            if (in == null || dir == null) throw new Problema(Idioma.t("No se pudo abrir ese archivo.", "That file could not be opened."));
            Disco disc = own != null ? null : revisar(uri);
            if (disc != null && disc.tipo != Disco.Tipo.CORRECTO) throw new Problema(motivo(disc));
            long total = own != null ? own.largo : largo(uri);
            if (total >= 0 && total < MIN_BYTES) throw new Problema(incompleto());
            part.delete();
            long need = 2 * Math.max(total, MIN_BYTES) + MARGEN, free = dir.getUsableSpace();  // la copia y la carpeta extraída
            if (free < need) {
                String gb = String.format("%.1f GB", (need - free) / 1e9);
                throw new Problema(Idioma.t("Falta espacio en el teléfono. Libera " + gb + " y prueba de nuevo.", "Not enough space on the phone. Free up " + gb + " and try again."));
            }
            try (FileOutputStream out = new FileOutputStream(part)) {
                byte[] buffer = new byte[1 << 20];
                long done = 0;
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
            if (disc == null) {
                try (FileInputStream copy = new FileInputStream(part)) { disc = revisar(copy.getChannel()); }
                if (disc.tipo != Disco.Tipo.CORRECTO) throw new Problema(motivo(disc));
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
        runOnUiThread(() -> { if (!closed) jugar(); });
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
            text.setText(Idioma.t("Guardando tu copia en la app", "Saving your copy in the app") + (total > 0 ? ": " + done * 100 / total + " %" : "...")
                    + "\n" + Idioma.t("No cierres la app.", "Do not close the app."));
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

    private void jugar() { Ajustes.revisar(this, this::mod); }

    /** El mod elegido se copia una vez, y de nuevo solo si la APK trae otro. */
    private void mod() {
        if (Ajustes.modListo(this)) { play(); return; }
        LinearLayout box = Estilo.pagina(this, "PES6 2026", "", "");
        box.addView(Estilo.bloque(this, "PES6 2026", Idioma.t("Preparando los equipos de 2026...", "Setting up the 2026 teams...")));
        new Thread(() -> {
            boolean ok = Ajustes.copiarMod(this);
            runOnUiThread(() -> {
                if (closed) return;
                if (ok) { play(); return; }
                LinearLayout again = Estilo.pagina(this, "PES6 2026", "", "");
                again.addView(Estilo.bloque(this, "PES6 2026", Idioma.t("No se pudo preparar. Revisa que quede espacio en el teléfono.",
                        "It could not be set up. Check that the phone has free space.")));
                LinearLayout row = new LinearLayout(this);
                row.addView(Estilo.boton(this, Idioma.t("Reintentar", "Try again"), true, v -> mod()));
                row.addView(Estilo.boton(this, Idioma.t("Jugar el original", "Play the original"), false, v -> { Ajustes.sinMod(this); play(); }));
                again.addView(row);
            });
        }).start();
    }

    private void play() {
        Registros.preguntar(this, () -> {
            startActivity(new Intent(this, Pes6Activity.class));
            finish();
        });
    }
}

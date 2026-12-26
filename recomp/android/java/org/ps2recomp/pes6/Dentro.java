package org.ps2recomp.pes6;

import java.io.Closeable;
import java.io.IOException;
import java.io.InputStream;
import java.util.zip.ZipEntry;
import java.util.zip.ZipFile;

/** La ISO que lleva la APK PERSONAL (tools/android_apk.sh --personal). Con ZipFile y no AssetManager: puede pasar de 2 GB. */
final class Dentro implements Closeable {

    static final String NOMBRE = "assets/pes6.iso";
    private final ZipFile zip;
    final InputStream in;
    final long largo;

    private Dentro(ZipFile zip, ZipEntry e) throws IOException { this.zip = zip; in = zip.getInputStream(e); largo = e.getSize(); }

    /** null si la APK no trae ISO, como la del grupo y la normal. */
    static Dentro abrir(String apk) throws IOException {
        ZipFile zip = new ZipFile(apk);
        ZipEntry e = zip.getEntry(NOMBRE);
        if (e != null) return new Dentro(zip, e);
        zip.close();
        return null;
    }

    static boolean hay(String apk) {
        try (Dentro d = abrir(apk)) { return d != null; } catch (IOException e) { return false; }
    }

    @Override public void close() throws IOException { zip.close(); }
}

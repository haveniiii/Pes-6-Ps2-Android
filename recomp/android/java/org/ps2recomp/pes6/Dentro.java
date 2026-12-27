package org.ps2recomp.pes6;

import java.io.Closeable;
import java.io.IOException;
import java.io.InputStream;
import java.util.zip.ZipEntry;
import java.util.zip.ZipFile;

/** Lo que solo lleva la APK PERSONAL (tools/android_apk.sh --personal): la ISO y el mod. Con ZipFile y no AssetManager: puede pasar de 2 GB. */
final class Dentro implements Closeable {

    static final String ISO = "assets/pes6.iso", MOD = "assets/pes6-2026.zip";
    private final ZipFile zip;
    final InputStream in;
    final long largo, crc;

    private Dentro(ZipFile zip, ZipEntry e) throws IOException { this.zip = zip; in = zip.getInputStream(e); largo = e.getSize(); crc = e.getCrc(); }

    /** null si la APK no lo trae, como la del grupo y la normal. */
    static Dentro abrir(String apk, String nombre) throws IOException {
        ZipFile zip = new ZipFile(apk);
        ZipEntry e = zip.getEntry(nombre);
        if (e != null) return new Dentro(zip, e);
        zip.close();
        return null;
    }

    static boolean hay(String apk, String nombre) {
        try (Dentro d = abrir(apk, nombre)) { return d != null; } catch (IOException e) { return false; }
    }

    @Override public void close() throws IOException { zip.close(); }
}

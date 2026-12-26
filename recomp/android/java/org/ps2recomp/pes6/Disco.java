package org.ps2recomp.pes6;

import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.security.MessageDigest;
import java.security.NoSuchAlgorithmException;
import java.util.regex.Matcher;
import java.util.regex.Pattern;

/**
 * Reconoce el disco (ISO 9660) antes de copiarlo. El código del juego va recompilado en la app, así que el ejecutable y los overlays
 * tienen que ser exactamente los mismos (sumas de tools/extract_disc.py). Sin clases de Android: tests/test_disco.py.
 */
final class Disco {

    enum Tipo { CORRECTO, COMPRIMIDO, OTRO_CODIGO, MODIFICADO, OTRO_DISCO, NO_ES_DISCO }

    static final String CODIGO = "SLES-54203";
    private static final String[][] SUMAS = {
        {"SLES_542.03", "ea3bad52bcc53acc5f007d0d286644245946260c"},
        {"OVER.AFS", "14c351d2805b2072887ea4b044af92419f03bd6d"},
    };
    private static final int SECTOR = 2048, MAX_CARPETA = 1 << 20;
    private static final Pattern SERIE = Pattern.compile("(S[A-Z]{3})_(\\d{3})\\.(\\d{2})");

    /** Lee desde una posición; devuelve cuántos bytes, o menos si se acaba el archivo. */
    interface Lector { int leer(long at, byte[] b, int n) throws IOException; }

    final Tipo tipo;
    final String codigo;  // el que trae el disco, "" si no se ve

    private Disco(Tipo tipo, String codigo) { this.tipo = tipo; this.codigo = codigo; }

    static Disco revisar(Lector in) throws IOException { return revisar(in, SUMAS); }

    static Disco revisar(Lector in, String[][] sums) throws IOException {
        byte[] b = new byte[SECTOR];
        int n = in.leer(0, b, SECTOR);
        if (empieza(b, n, 'P', 'K') || empieza(b, n, '7', 'z', 0xBC, 0xAF) || empieza(b, n, 'R', 'a', 'r', '!') || empieza(b, n, 0x1F, 0x8B)
                || empieza(b, n, 'C', 'I', 'S', 'O') || empieza(b, n, 'Z', 'I', 'S', 'O') || empieza(b, n, 'M', 'C', 'o', 'm', 'p', 'r'))
            return new Disco(Tipo.COMPRIMIDO, "");
        if (in.leer(16L * SECTOR, b, SECTOR) < SECTOR || b[0] != 1 || !new String(b, 1, 5, StandardCharsets.ISO_8859_1).equals("CD001"))
            return new Disco(Tipo.NO_ES_DISCO, "");
        long at = le32(b, 156 + 2) * SECTOR, size = le32(b, 156 + 10);
        if (size > MAX_CARPETA) return new Disco(Tipo.OTRO_DISCO, "");
        byte[] root = new byte[(int) size];
        if (in.leer(at, root, root.length) < root.length) return new Disco(Tipo.OTRO_DISCO, "");
        long[][] found = new long[sums.length][];
        String serie = "";
        for (int i = 0; i + 33 < root.length; ) {
            int len = root[i] & 255;
            if (len == 0) { i = (i / SECTOR + 1) * SECTOR; continue; }  // los registros no cruzan sectores
            int name = root[i + 32] & 255;
            if (len < 34 || i + len > root.length || 33 + name > len) break;
            String s = new String(root, i + 33, name, StandardCharsets.ISO_8859_1).split(";")[0];
            Matcher m = SERIE.matcher(s);
            if (m.matches()) serie = m.group(1) + "-" + m.group(2) + m.group(3);
            for (int k = 0; k < sums.length; k++) if (s.equals(sums[k][0])) found[k] = new long[] {le32(root, i + 2) * SECTOR, le32(root, i + 10)};
            i += len;
        }
        if (!serie.equals(CODIGO)) return new Disco(serie.isEmpty() ? Tipo.OTRO_DISCO : Tipo.OTRO_CODIGO, serie);
        for (int k = 0; k < sums.length; k++)
            if (found[k] == null || !sha1(in, found[k][0], found[k][1]).equals(sums[k][1])) return new Disco(Tipo.MODIFICADO, serie);
        return new Disco(Tipo.CORRECTO, serie);
    }

    private static String sha1(Lector in, long at, long size) throws IOException {
        MessageDigest d;
        try { d = MessageDigest.getInstance("SHA-1"); } catch (NoSuchAlgorithmException e) { throw new IOException(e); }
        byte[] b = new byte[1 << 20];
        for (long left = size; left > 0; ) {
            int want = (int) Math.min(left, b.length), n = in.leer(at, b, want);
            if (n < want) return "";
            d.update(b, 0, n);
            at += n;
            left -= n;
        }
        StringBuilder s = new StringBuilder();
        for (byte x : d.digest()) s.append(String.format("%02x", x));
        return s.toString();
    }

    private static boolean empieza(byte[] b, int n, int... magic) {
        if (n < magic.length) return false;
        for (int i = 0; i < magic.length; i++) if ((b[i] & 255) != magic[i]) return false;
        return true;
    }

    private static long le32(byte[] b, int i) { return b[i] & 255L | (b[i + 1] & 255L) << 8 | (b[i + 2] & 255L) << 16 | (b[i + 3] & 255L) << 24; }
}

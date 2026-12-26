package org.ps2recomp.pes6;

import java.nio.charset.StandardCharsets;

/** Reconoce el disco por el principio del archivo (ISO 9660), antes de copiarlo. Sin clases de Android: tests/test_disco.py. */
final class Disco {

    enum Tipo { CORRECTO, COMPRIMIDO, OTRO_DISCO, NO_ES_DISCO }

    static final int CABEZA = 4 << 20;  // con esto alcanza para el índice y la carpeta principal
    private static final int SECTOR = 2048;
    private static final String PES6 = "SLES_542.03";  // el ejecutable que lee recomp/iso_extract.h

    private Disco() {}

    /** b: los primeros n bytes del archivo. */
    static Tipo revisar(byte[] b, int n) {
        if (empieza(b, n, 'P', 'K') || empieza(b, n, '7', 'z', 0xBC, 0xAF) || empieza(b, n, 'R', 'a', 'r', '!') || empieza(b, n, 0x1F, 0x8B)
                || empieza(b, n, 'C', 'I', 'S', 'O') || empieza(b, n, 'Z', 'I', 'S', 'O') || empieza(b, n, 'M', 'C', 'o', 'm', 'p', 'r'))
            return Tipo.COMPRIMIDO;
        int pvd = 16 * SECTOR;
        if (n < pvd + SECTOR || b[pvd] != 1 || !new String(b, pvd + 1, 5, StandardCharsets.ISO_8859_1).equals("CD001")) return Tipo.NO_ES_DISCO;
        long at = le32(b, pvd + 156 + 2) * SECTOR, size = le32(b, pvd + 156 + 10);
        if (at + size > n) return Tipo.OTRO_DISCO;
        String root = new String(b, (int) at, (int) size, StandardCharsets.ISO_8859_1);
        return root.contains(PES6) ? Tipo.CORRECTO : Tipo.OTRO_DISCO;
    }

    private static boolean empieza(byte[] b, int n, int... magic) {
        if (n < magic.length) return false;
        for (int i = 0; i < magic.length; i++) if ((b[i] & 255) != magic[i]) return false;
        return true;
    }

    private static long le32(byte[] b, int i) { return b[i] & 255L | (b[i + 1] & 255L) << 8 | (b[i + 2] & 255L) << 16 | (b[i + 3] & 255L) << 24; }
}

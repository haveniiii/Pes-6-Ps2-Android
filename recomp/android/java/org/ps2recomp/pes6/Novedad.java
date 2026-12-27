package org.ps2recomp.pes6;

/** Aviso de versión nueva que llega con la respuesta de Acceso. Sin clases de Android: tests/test_acceso.py lo prueba en el PC. */
final class Novedad {

    final String nombre, enlace, texto;

    private Novedad(String nombre, String enlace, String texto) { this.nombre = nombre; this.enlace = enlace; this.texto = texto; }

    /** Estado, nombre, enlace ("-": sin botón de descarga, desde la 0.4), texto en español y en inglés, uno por línea. null: no hay versión nueva, o la respuesta no es la esperada. */
    static Novedad leer(String answer, boolean english) {
        String[] l = answer.split("\n", -1);
        if (l.length != 5 || !l[1].matches("[0-9A-Za-z. -]{1,20}") || !l[2].matches("-|https://[0-9A-Za-z.-]{1,100}/[0-9A-Za-z._~/?=&%+-]{0,200}")) return null;
        String s = l[english ? 4 : 3];
        return s.isEmpty() || s.length() > 400 ? null : new Novedad(l[1], l[2], s);
    }
}

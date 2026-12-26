package org.ps2recomp.pes6;

import java.util.Locale;

/** Textos propios en dos idiomas: español si el teléfono está en español, inglés para los demás (docs/idioma.md). */
final class Idioma {

    /** La licencia de las letras pide este texto exacto (recomp/fonts): no se traduce. */
    static final String HD_TEXT = "Mod PES6 HD Text Original creado por PityCharly.";

    private Idioma() {}

    static String t(String es, String en) { return Locale.getDefault().getLanguage().equals("es") ? es : en; }
}

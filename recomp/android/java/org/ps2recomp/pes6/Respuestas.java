package org.ps2recomp.pes6;

import java.util.ArrayList;
import java.util.List;

/** Conversación de este teléfono, como la manda /v1/respuestas (docs/aviso.md). Sin clases de Android: tests/test_comentarios.py lo prueba en el PC. */
final class Respuestas {

    static final class Mensaje {
        final boolean nuestro;  // false: lo escribió el jugador
        final String id, texto;
        Mensaje(boolean nuestro, String id, String texto) { this.nuestro = nuestro; this.id = id; this.texto = texto; }
    }

    private Respuestas() {}

    /** Del comentario anterior a las últimas respuestas en adelante. Vacía si no hay respuestas; lo que no tenga la forma esperada se salta. */
    static List<Mensaje> leer(String answer) {
        List<Mensaje> all = new ArrayList<>();
        int last = -1;
        for (String l : answer.split("\n")) {
            if (!l.matches("(?s)[rc] [0-9a-f]{16} .{1,500}")) continue;
            if (l.charAt(0) == 'r') last = all.size();
            all.add(new Mensaje(l.charAt(0) == 'r', l.substring(2, 18), l.substring(19).replace('\u2028', '\n')));
        }
        if (last < 0) return new ArrayList<>();
        while (last > 0 && all.get(last).nuestro) last--;
        return all.subList(last, all.size());
    }

    /** El número de la última respuesta; "" si no hay. */
    static String ultima(List<Mensaje> talk) {
        String id = "";
        for (Mensaje m : talk) if (m.nuestro) id = m.id;
        return id;
    }
}

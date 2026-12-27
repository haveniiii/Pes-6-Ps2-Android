package org.ps2recomp.pes6;

import java.io.BufferedReader;
import java.io.EOFException;
import java.io.IOException;
import java.io.InputStream;
import java.util.ArrayList;
import java.util.List;
import java.util.Locale;
import java.util.regex.Matcher;
import java.util.regex.Pattern;

/**
 * Convierte pes6.log o partido.log en el resumen que se envía (docs/registros.md). Nunca copia líneas: de cada una conocida
 * saca solo números y palabras de una lista cerrada, así que un nombre, una IP o un código no pueden pasar. El servidor
 * vuelve a filtrar lo mismo (server/registros.py, CAMPOS). Sin clases de Android: tests/test_resumen.py lo prueba en el PC.
 */
final class Resumen {

    private static final int MAX_PARTIDOS = 20, MAX_VENTANAS = 720, MAX_RED = 400, MAX_EQUIPO = 400, ULTIMOS = 24, MAX_VEL = 1200, MAX_BAJAS = 40;
    private static final String N = "(\\d{1,10}(?:\\.\\d{1,3})?)";
    private static final Pattern ESCALA = Pattern.compile("\\[gs\\] Vulkan renderer, scale ([1-8])\\b");
    private static final Pattern GPU = Pattern.compile("\\[gpu\\] (.{1,60}) vulkan=[\\d.]+ driver=(\\d{1,10}) mezcla=(doble|alterna)$");
    private static final Pattern GPU_ERROR = Pattern.compile("\\[vk\\] vk[A-Za-z]{1,40}: (-\\d{1,10})$");
    static final Pattern ESCENA = Pattern.compile("\\[pes6\\] escena (\\d{1,10})/(\\d{1,10})/(\\d{1,10})");
    private static final Pattern LOGICA = Pattern.compile("\\[pes6\\] logica/s=" + N);
    private static final Pattern CUADROS = Pattern.compile("\\[cuadros\\] dibujados/s=" + N + ".*peor=" + N + "ms");
    private static final Pattern PERF = Pattern.compile("\\[perf\\] .*audio_underruns=\\+(\\d{1,10})");
    /** Lo que mide el juego cada segundo (ps2xSecondRow, en el runtime). El primero es la velocidad, en % de la normal. */
    private static final String[] SEG_CAMPOS = {"vel", "ee", "vu", "gif", "cola", "red", "gpu", "mhz", "max", "prim", "draw", "cuad"};
    private static final Pattern SEG = Pattern.compile("\\[seg\\] " + String.join("=(-?\\d{1,7}) ", SEG_CAMPOS) + "=(-?\\d{1,7}) rep=([01])$");
    private static final int NORMAL = 97, BAJA = 90, CUADROS_BAJOS = 50;
    private static final Pattern RED = Pattern.compile("\\[net\\] turno=(\\d{1,10}) ping=" + N + "ms esperas=(\\d{1,10})/600 espera_media=" + N
            + "ms peor=" + N + "ms (directo|por el servidor)( SEPARADOS)?");
    private static final Pattern CORTE = Pattern.compile("\\[net\\] (?:se perdio al rival|los partidos se separaron) en el turno (\\d{1,10})(?: causa=(propia|sin-contacto|callado|quieto))?");
    private static final Pattern PARADA = Pattern.compile("\\[net\\] app detenida (\\d{1,10}) ms$");
    private static final Pattern EVENTO = Pattern.compile("(\\d{1,9}) (fondo|apagada|frente|sin-red|con-red|cambio-red|fin)");
    private static final Pattern FIN = Pattern.compile("\\[online\\] fin del partido: (fin|perdido|separado|mod|carga)$");
    private static final Pattern EQUIPO = Pattern.compile(
            "(\\d{1,9}) (-|-?\\d{1,3}\\.\\d) (\\d{1,3}) ([01]) (\\d) (wifi|movil|otra|sin)");

    private static final class Partido {
        final List<String> fps = new ArrayList<>(), peor = new ArrayList<>(), logica = new ArrayList<>();
        long perf, audio;
        final List<String> vel = new ArrayList<>();
        final List<long[]> bajas = new ArrayList<>();  // segundo y campos de los más lentos
        final long[] suma = new long[SEG_CAMPOS.length];
        long segundos, normales, rep, repVel;

        /** Lo más bajo entre la velocidad y los cuadros, en % de lo normal: la imagen puede ir a tirones con el juego a su velocidad. */
        private static long peor(long[] x) { return Math.min(x[1], x[SEG_CAMPOS.length] * 100 / 60); }

        /** Un -1 es un dato que el teléfono no deja leer: no se manda. */
        private static void campos(StringBuilder b, long[] x, int from) {
            for (int i = 0; i < SEG_CAMPOS.length; i++)
                if (x[from + i] >= 0) b.append(b.charAt(b.length() - 1) == '{' ? "\"" : ",\"").append(SEG_CAMPOS[i]).append("\":").append(x[from + i]);
        }

        void segundo(Matcher m) {
            long[] x = new long[SEG_CAMPOS.length + 2];
            x[0] = segundos++;
            for (int i = 1; i < x.length; i++) x[i] = Long.parseLong(m.group(i));
            if (vel.size() < MAX_VEL) vel.add(Long.toString(x[1]));
            if (x[x.length - 1] == 1) { rep++; repVel += x[1]; }
            if (x[1] >= NORMAL && x[SEG_CAMPOS.length] >= CUADROS_BAJOS) { normales++; for (int i = 0; i < suma.length; i++) suma[i] += x[i + 1]; }
            if (x[1] >= BAJA && x[SEG_CAMPOS.length] >= CUADROS_BAJOS) return;
            bajas.add(x);
            if (bajas.size() <= MAX_BAJAS) return;
            int fast = 0;
            for (int i = 1; i < bajas.size(); i++) if (peor(bajas.get(i)) > peor(bajas.get(fast))) fast = i;
            bajas.remove(fast);
        }

        /** Los segundos lentos, y el promedio de los normales para compararlos. */
        void lentos(StringBuilder b) {
            lista(b, "vel", vel);
            if (rep > 0) b.append(",\"rep_s\":").append(rep).append(",\"rep_vel\":").append(repVel / rep);
            if (bajas.isEmpty()) return;
            List<String> all = new ArrayList<>();
            for (long[] x : bajas) {
                StringBuilder one = new StringBuilder("{\"s\":" + x[0]);
                campos(one, x, 1);
                all.add(one.append(",\"rep\":").append(x[x.length - 1] == 1).append('}').toString());
            }
            lista(b, "bajas", all);
            if (normales == 0) return;
            b.append(",\"normal\":{");
            long[] media = new long[suma.length];
            for (int i = 0; i < suma.length; i++) media[i] = Math.floorDiv(suma[i], normales);
            campos(b, media, 0);
            b.append('}');
        }
    }

    private Resumen() {}

    /** Deja solo letras, números y signos simples: para el modelo del teléfono y la versión. */
    static String limpio(String s, int max) {
        String t = s == null ? "" : s.replaceAll("[^0-9A-Za-z .+()_-]", "").trim();
        return t.length() > max ? t.substring(0, max).trim() : t;
    }

    /** Texto libre como cadena JSON solo ASCII. */
    static String json(String s) {
        StringBuilder out = new StringBuilder("\"");
        for (char c : s.toCharArray())
            if (c < ' ' || c > '~' || c == '"' || c == '\\') out.append(String.format(Locale.ROOT, "\\u%04x", (int) c));
            else out.append(c);
        return out.append('"').toString();
    }

    static void campo(StringBuilder out, String key, String value) {
        if (!value.isEmpty()) out.append(",\"").append(key).append("\":\"").append(value).append('"');
    }

    /** Los campos del registro del juego, cada uno con su coma delante. */
    static void juego(BufferedReader log, StringBuilder out) throws IOException {
        List<Partido> partidos = new ArrayList<>();
        List<String> red = new ArrayList<>(), ultimos = new ArrayList<>(), paradas = new ArrayList<>();
        Partido actual = null;
        String escena = null, fin = null, corte = null, causa = null, escala = null, gpu = null, driver = null, mezcla = null, gpuError = null;
        boolean vulkan = true;
        for (String s; (s = log.readLine()) != null; ) {
            if (s.indexOf('[') < 0) continue;
            Matcher m;
            if (s.contains("[cuadros]")) {
                if (!(m = CUADROS.matcher(s)).find()) continue;
                ultimos.add(numero(m.group(1)));
                if (ultimos.size() > ULTIMOS) ultimos.remove(0);
                if (actual != null && actual.fps.size() < MAX_VENTANAS) {
                    actual.fps.add(numero(m.group(1)));
                    actual.peor.add(numero(m.group(2)));
                }
            } else if (s.contains("[pes6]")) {
                if ((m = ESCENA.matcher(s)).find()) {
                    escena = "[" + Long.parseLong(m.group(1)) + "," + Long.parseLong(m.group(2)) + "," + Long.parseLong(m.group(3)) + "]";
                    if (!m.group(1).equals("8")) actual = null;
                    else if (actual == null) {
                        partidos.add(actual = new Partido());
                        if (partidos.size() > MAX_PARTIDOS) partidos.remove(0);
                    }
                } else if (actual != null && actual.logica.size() < MAX_VENTANAS && (m = LOGICA.matcher(s)).find()) {
                    actual.logica.add(numero(m.group(1)));
                }
            } else if (s.contains("[perf]")) {
                if (actual != null && (m = PERF.matcher(s)).find()) { actual.perf++; actual.audio += Long.parseLong(m.group(1)); }
            } else if (s.contains("[seg]")) {
                if (actual != null && (m = SEG.matcher(s)).find()) actual.segundo(m);
            } else if (s.contains("[net]")) {
                if ((m = RED.matcher(s)).find()) {
                    red.add("{\"turno\":" + numero(m.group(1)) + ",\"ping\":" + numero(m.group(2)) + ",\"esperas\":" + numero(m.group(3))
                            + ",\"media\":" + numero(m.group(4)) + ",\"peor\":" + numero(m.group(5))
                            + ",\"directo\":" + m.group(6).equals("directo") + ",\"separado\":" + (m.group(7) != null) + "}");
                    if (red.size() > MAX_RED) red.remove(0);
                } else if ((m = CORTE.matcher(s)).find()) { corte = numero(m.group(1)); causa = m.group(2); }
                else if ((m = PARADA.matcher(s)).find() && paradas.size() < 50) paradas.add(numero(m.group(1)));
            } else if (s.contains("[online]")) {
                if ((m = FIN.matcher(s)).find()) fin = m.group(1);
            } else if (s.contains("[gpu]")) {
                if ((m = GPU.matcher(s)).find()) { gpu = limpio(m.group(1), 40); driver = numero(m.group(2)); mezcla = m.group(3); }
            } else if (s.contains("[vk]")) {
                if (gpuError == null && (m = GPU_ERROR.matcher(s)).find()) gpuError = m.group(1);  // el primero: los demás vienen de él
            } else if (s.contains("[gs] Vulkan no disponible")) vulkan = false;
            else if ((m = ESCALA.matcher(s)).find()) escala = m.group(1);
        }
        out.append(",\"vulkan\":").append(vulkan);
        if (gpu != null) {
            campo(out, "gpu", gpu);
            out.append(",\"driver\":").append(driver);
            campo(out, "mezcla", mezcla);
        }
        if (gpuError != null) out.append(",\"gpu_error\":").append(Long.parseLong(gpuError));
        if (escala != null) out.append(",\"escala\":").append(escala);
        if (escena != null) out.append(",\"escena\":").append(escena);
        lista(out, "ultimos_fps", ultimos);
        List<String> p = new ArrayList<>();
        for (Partido x : partidos) {
            StringBuilder b = new StringBuilder("{\"perf\":").append(x.perf).append(",\"audio\":").append(x.audio);
            lista(b, "fps", x.fps);
            lista(b, "peor_ms", x.peor);
            lista(b, "logica", x.logica);
            x.lentos(b);
            p.add(b.append('}').toString());
        }
        lista(out, "partidos", p);
        lista(out, "red", red);
        if (corte != null) out.append(",\"turno_corte\":").append(corte);
        if (causa != null) campo(out, "causa", causa);
        lista(out, "paradas_ms", paradas);
        if (fin != null) campo(out, "fin", fin);
    }

    /** Las muestras del teléfono: "segundos temperatura batería cargando térmico red" (Registros.muestra), y los avisos "segundos qué". */
    static void equipo(BufferedReader tel, StringBuilder out) throws IOException {
        List<String> all = new ArrayList<>(), eventos = new ArrayList<>();
        String last = null;
        for (String s; (s = tel.readLine()) != null; ) {
            Matcher m = EQUIPO.matcher(s);
            if (!m.matches()) {
                if ((m = EVENTO.matcher(s)).matches() && eventos.size() < 100) eventos.add("{\"s\":" + numero(m.group(1)) + ",\"que\":\"" + m.group(2) + "\"}");
                continue;
            }
            last = m.group(1);
            all.add("{\"s\":" + numero(last) + (m.group(2).equals("-") ? "" : ",\"temp\":" + Double.parseDouble(m.group(2))) + ",\"bateria\":" + numero(m.group(3))
                    + ",\"cargando\":" + m.group(4).equals("1") + ",\"termico\":" + m.group(5) + ",\"red\":\"" + m.group(6) + "\"}");
        }
        if (last != null) out.append(",\"dur_s\":").append(numero(last));
        while (all.size() > MAX_EQUIPO) for (int i = all.size() - 1; i > 0; i -= 2) all.remove(i - 1);  // sesión larga: la mitad de las muestras
        lista(out, "equipo", all);
        lista(out, "eventos", eventos);
    }

    private static String numero(String s) {  // JSON no admite ceros a la izquierda
        return s.indexOf('.') < 0 ? Long.toString(Long.parseLong(s)) : Double.toString(Double.parseDouble(s));
    }

    private static void lista(StringBuilder out, String key, List<String> items) {
        if (!items.isEmpty()) out.append(",\"").append(key).append("\":[").append(String.join(",", items)).append(']');
    }

    // ---- dónde se quedó pegada: la traza de Android cuando la app no responde. Solo salen bibliotecas, clases y posiciones.

    private static final Pattern HILO = Pattern.compile("\"(.*)\" .*\\btid=(\\d{1,9}) ([A-Za-z]{1,20}).*");
    private static final Pattern NATIVA = Pattern.compile("\\s+native: #\\d+ pc ([0-9a-f]{1,16})\\s+(?:\\S*/)?([0-9A-Za-z_.+-]{1,60}\\.so)\\b.*");
    private static final Pattern JAVA = Pattern.compile("\\s+at ([A-Za-z0-9_.$]{1,90})\\((?:[A-Za-z0-9_]{1,40}\\.java:(\\d{1,6})|[^)]*)\\)");
    private static final Pattern TOMADO = Pattern.compile(".*held by thread (\\d{1,9}).*");

    /** Qué esperaba Android: es la descripción del cierre reducida a una palabra. */
    static String espera(String why) {
        return why == null ? "otro" : why.contains("focused window") ? "sin-ventana" : why.contains("KeyEvent") ? "tecla"
                : why.contains("MotionEvent") ? "toque" : "otro";
    }

    /** El hilo de la pantalla, el del juego y el que tiene tomado lo que espera el de la pantalla. */
    static void pegada(BufferedReader trace, StringBuilder out) throws IOException {
        List<String> all = new ArrayList<>(), frames = new ArrayList<>();
        String name = null, state = null, holder = null;
        for (int lines = 0; lines++ < 60_000 && all.size() < 4; ) {
            String s = trace.readLine();
            Matcher m = s == null ? null : HILO.matcher(s);
            boolean head = m != null && m.matches();
            if (name != null && (s == null || head || s.isEmpty())) {
                StringBuilder one = new StringBuilder("{\"hilo\":\"" + name + "\",\"estado\":\"" + state + "\"");
                lista(one, "pila", frames);
                all.add(one.append('}').toString());
                name = null;
            }
            if (s == null) break;
            if (head) {
                name = m.group(1).equals("main") || m.group(1).equals("SDLThread") ? m.group(1) : m.group(2).equals(holder) ? "otro" : null;
                state = m.group(3);
                frames = new ArrayList<>();
            } else if (name != null) {
                if (name.equals("main") && holder == null && (m = TOMADO.matcher(s)).matches()) holder = m.group(1);
                if (frames.size() >= 24) continue;
                if ((m = NATIVA.matcher(s)).matches()) frames.add("\"" + m.group(2) + "+" + m.group(1) + "\"");
                else if ((m = JAVA.matcher(s)).matches()) frames.add("\"" + m.group(1) + (m.group(2) == null ? "" : ":" + m.group(2)) + "\"");
            }
        }
        lista(out, "hilos", all);
    }

    // ---- dónde se cayó: el informe de Android (tombstone.proto) trae además memoria y rutas; solo se leen biblioteca y posición.

    static void pila(InputStream in, StringBuilder out) throws IOException {
        byte[] b = new byte[4 << 20];
        int n = 0;
        for (int r; n < b.length && (r = in.read(b, n, b.length - n)) > 0; ) n += r;
        long tid = -1;
        for (Proto p = new Proto(b, 0, n); p.next(); ) if (p.field == 6 && p.wire == 0) tid = p.value;
        for (Proto p = new Proto(b, 0, n); p.next(); ) {
            if (p.field != 16 || p.wire != 2) continue;
            long key = -1;
            Proto thread = null;
            for (Proto e = p.inside(); e.next(); ) {
                if (e.field == 1 && e.wire == 0) key = e.value;
                if (e.field == 2 && e.wire == 2) thread = e.inside();
            }
            if (key != tid || thread == null) continue;
            List<String> frames = new ArrayList<>();
            while (thread.next() && frames.size() < 32) {
                if (thread.field != 4 || thread.wire != 2) continue;
                String lib = "", pc = "";
                for (Proto f = thread.inside(); f.next(); ) {
                    if (f.field == 1 && f.wire == 0) pc = Long.toHexString(f.value);
                    if (f.field == 6 && f.wire == 2) {
                        String path = f.text();
                        lib = path.substring(path.lastIndexOf('/') + 1);
                    }
                }
                if (!lib.matches("[0-9A-Za-z_.+-]{1,60}\\.so")) lib = "";  // solo bibliotecas, nunca otras rutas
                if (!pc.isEmpty()) frames.add("{\"pc\":\"" + pc + "\"" + (lib.isEmpty() ? "" : ",\"lib\":\"" + lib + "\"") + "}");
            }
            lista(out, "pila", frames);
            return;
        }
    }

    /** Lector mínimo de protobuf. */
    private static final class Proto {
        final byte[] b;
        final int end;
        int at, field, wire, from, to;
        long value;

        Proto(byte[] b, int at, int end) { this.b = b; this.at = at; this.end = end; }

        boolean next() throws IOException {
            if (at >= end) return false;
            long key = varint();
            field = (int) (key >>> 3);
            wire = (int) (key & 7);
            if (wire == 0) { value = varint(); return true; }
            long size = wire == 1 ? 8 : wire == 5 ? 4 : wire == 2 ? varint() : -1;
            if (size < 0 || size > end - at) throw new EOFException("informe cortado");
            from = at;
            to = at += (int) size;
            return true;
        }

        Proto inside() { return new Proto(b, from, to); }

        String text() { return new String(b, from, to - from, java.nio.charset.StandardCharsets.UTF_8); }

        private long varint() throws IOException {
            long v = 0;
            for (int shift = 0; shift < 64; shift += 7) {
                if (at >= end) throw new EOFException("informe cortado");
                byte x = b[at++];
                v |= (long) (x & 127) << shift;
                if (x >= 0) return v;
            }
            throw new IOException("varint");
        }
    }

    /**
     * told: el nivel que da el aviso de Android; level: el que da el medidor, fuera de 0-100 si no hay. En el Redmi el aviso llegó siempre con
     * 85 % y 23,6 grados: si no calza con el medidor, su temperatura tampoco vale y no se anota.
     */
    static String muestra(long s, float temp, int told, int level, boolean charging, int thermal, String net) {
        boolean known = level >= 0 && level <= 100;
        String t = known && Math.abs(level - told) > 3 ? "-" : String.format(Locale.ROOT, "%.1f", temp);
        return String.format(Locale.ROOT, "%d %s %d %d %d %s", s, t, known ? level : told, charging ? 1 : 0, thermal, net);
    }
}

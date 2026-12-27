// Carpeta "mods": un .zip con cambios propios para la partida de opciones, que es donde el juego guarda jugadores, plantillas,
// formaciones, clubes y camisetas. Se aplican sobre una copia en una tarjeta de memoria propia del mod: el disco y la tarjeta
// normal no se tocan, y al quitar el .zip el juego vuelve a la de siempre. El partido online no lee
// tarjetas: escribe los mismos cambios en la memoria (patchMemory).
//   mod.txt      nombre=..., formato=1
//   partida.bin  "PES6MOD1" y registros {u32 posición, u32 largo, bytes} sobre la partida ya descifrada
//   base/        opcional: partida de opciones en blanco y sus íconos, por si no hay ninguna guardada
//   imagenes.bin opcional: archivos de 0_TEXT.AFS cambiados o nuevos (caras, camisetas); se intercalan al leer el disco
//   programa.bin opcional: datos del ejecutable que cambian en memoria (listas de archivos y de camisetas)
#pragma once
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>
#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>
#include <zlib.h>

namespace pes6::mods {

namespace fs = std::filesystem;
using Bytes = std::vector<uint8_t>;

constexpr const char *kSave = "BESLES-54203PES6OPT";
constexpr size_t kSaveSize = 1191936, kKeySize = 446, kMaxFile = 64u << 20;
struct Block { uint32_t at, size; };  // cada uno con su suma 8 bytes antes
constexpr Block kBlocks[] = {{5144, 1268}, {9544, 4730}, {14288, 22816}, {37116, 620000}, {657956, 93501}, {751472, 12320},
                             {763804, 147328}, {911144, 259364}, {1170520, 21032}};

struct Active {
    fs::path card;      // tarjeta 1 que debe usar el juego; vacía sin mod
    std::string name, error;
    fs::path images, program;  // vacíos si el mod no los trae o todavía no se aplicó
    std::string id;     // huella del .zip aplicado: online solo se juntan los que tienen la misma
    fs::path changes;   // partida.bin, para el partido online, que no lee la tarjeta
};

inline uint16_t u16(const uint8_t *p) { return uint16_t(p[0] | p[1] << 8); }
inline uint32_t u32(const uint8_t *p) { return u16(p) | uint32_t(u16(p + 2)) << 16; }
inline void put32(uint8_t *p, uint32_t v) { for (int i = 0; i < 4; ++i) p[i] = uint8_t(v >> 8 * i); }

inline Bytes readFile(const fs::path &p) {
    std::ifstream f(p, std::ios::binary);
    return {std::istreambuf_iterator<char>(f), {}};
}

inline void writeFile(const fs::path &p, const Bytes &data) {  // entero o nada: un corte no deja la partida a medias
    const fs::path tmp = p.string() + ".tmp";
    {
        std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
        if (!f.write(reinterpret_cast<const char *>(data.data()), std::streamsize(data.size())) || !f.flush())
            throw std::runtime_error("no se pudo escribir " + p.string());
    }
    fs::rename(tmp, p);
}

inline Bytes unpack(const uint8_t *src, uint32_t packed, uint32_t size) {
    Bytes out(size + 1);  // uno de más: así se nota si trae más de lo que dice
    z_stream z{};
    if (inflateInit2(&z, -MAX_WBITS) != Z_OK) throw std::runtime_error("sin memoria");
    z.next_in = const_cast<uint8_t *>(src), z.avail_in = packed, z.next_out = out.data(), z.avail_out = size + 1;
    const int rc = inflate(&z, Z_FINISH);
    const bool ok = rc == Z_STREAM_END && z.total_out == size;
    inflateEnd(&z);
    if (!ok) throw std::runtime_error("el archivo comprimido está dañado");
    out.resize(size);
    return out;
}

// Un .zip común: guardado o comprimido, sin clave ni zip64. Los nombres solo sirven de clave; nunca se usan como ruta.
inline std::map<std::string, Bytes> unzip(const Bytes &z) {
    const std::runtime_error bad("no es un .zip válido");
    size_t end = z.size() < 22 ? 0 : z.size() - 22;
    if (z.size() < 22) throw bad;
    while (u32(&z[end]) != 0x06054B50u) if (end-- == 0) throw bad;
    std::map<std::string, Bytes> files;
    size_t at = u32(&z[end + 16]);
    for (int n = u16(&z[end + 10]); n > 0; --n) {
        if (at > z.size() || z.size() - at < 46 || u32(&z[at]) != 0x02014B50u) throw bad;
        const uint8_t *c = &z[at];
        const uint32_t flags = u16(c + 8), method = u16(c + 10), crc = u32(c + 16), packed = u32(c + 20), size = u32(c + 24), local = u32(c + 42);
        const size_t nameLen = u16(c + 28), next = at + 46 + nameLen + u16(c + 30) + u16(c + 32);
        if (next > z.size() || local > z.size() || z.size() - local < 30 || size > kMaxFile || flags & 1 || (method != 0 && method != 8)) throw bad;
        const std::string name(reinterpret_cast<const char *>(c + 46), nameLen);
        const size_t data = local + size_t(30) + u16(&z[local + 26]) + u16(&z[local + 28]);
        if (data > z.size() || z.size() - data < packed || (method == 0 && packed != size)) throw bad;
        Bytes out = method ? unpack(z.data() + data, packed, size) : Bytes(z.begin() + long(data), z.begin() + long(data + size));
        if (crc32(0, out.data(), uInt(out.size())) != crc) throw bad;
        files[name] = std::move(out);
        at = next;
    }
    return files;
}

// La clave que cifra la partida está en el disco: memorycard.ovl, archivo 19 de OVER.AFS.
inline Bytes saveKey(const fs::path &disc) {
    std::ifstream f(disc / "OVER.AFS", std::ios::binary);
    uint8_t entry[4] = {};
    f.seekg(8 + 8 * 19);
    f.read(reinterpret_cast<char *>(entry), 4);
    Bytes key(kKeySize);
    f.seekg(std::streamoff(u32(entry)) + 0x38A90);
    if (!f.read(reinterpret_cast<char *>(key.data()), std::streamsize(key.size()))) throw std::runtime_error("no se pudo leer OVER.AFS");
    return key;
}

inline void crypt(Bytes &save, const Bytes &key, bool encode) {
    for (const Block &b : kBlocks) {
        uint32_t sum = 0;
        for (uint32_t i = 0; i < b.size / 4; ++i) {
            uint8_t *p = &save[b.at + 4 * i];
            const uint32_t v = u32(p), k = key[i % key.size()], w = encode ? (v ^ 0x7AB3684Cu) + k : (v - k) ^ 0x7AB3684Cu;
            sum += encode ? w : v;
            put32(p, w);
        }
        if (encode) put32(&save[b.at - 8], sum);
        else if (u32(&save[b.at - 8]) != sum) throw std::runtime_error("la partida de opciones está dañada");
    }
}

inline Bytes patched(Bytes save, const Bytes &changes, const Bytes &key) {
    if (save.size() != kSaveSize) throw std::runtime_error("la partida de opciones no es de este juego");
    if (changes.size() < 8 || std::memcmp(changes.data(), "PES6MOD1", 8) != 0) throw std::runtime_error("partida.bin no es de un mod");
    crypt(save, key, false);
    for (uint32_t team : {1u, 153u})  // cada formación empieza con su número de equipo: si no, la clave no es la de este disco
        if (u16(&save[677202 + 364 * team]) != team) throw std::runtime_error("la partida de opciones no es de este disco");
    for (size_t at = 8; at < changes.size();) {
        if (changes.size() - at < 8) throw std::runtime_error("partida.bin está cortado");
        const uint32_t to = u32(&changes[at]), n = u32(&changes[at + 4]);
        at += 8;
        const bool fits = std::any_of(std::begin(kBlocks), std::end(kBlocks), [&](const Block &b) {
            return to >= b.at && to - b.at <= b.size / 4 * 4 && n <= b.size / 4 * 4 - (to - b.at);
        });
        if (!fits || n > changes.size() - at) throw std::runtime_error("partida.bin cambia algo fuera de los datos");
        std::copy_n(changes.begin() + long(at), n, save.begin() + long(to));
        at += n;
    }
    crypt(save, key, true);
    return save;
}

// 0_TEXT.AFS visto con los cambios del mod: la tabla en memoria y cada archivo desde el disco o desde imagenes.bin. El juego suma los
// largos desde el archivo 0, así que todo va seguido, en orden y a sectores enteros.
//   imagenes.bin: "PES6IMG1", u32 archivos en total, u32 cambiados, {u32 archivo, u32 posición aquí, u32 largo} en orden, datos
class Images {
public:
    Images(fs::path original, fs::path changed) : files_{std::move(original), std::move(changed)} {
        const std::runtime_error bad("imagenes.bin está dañado"), disc("no se pudo leer 0_TEXT.AFS");
        std::error_code ec;
        const uint64_t discSize = fs::file_size(files_[0], ec), modSize = ec ? 0 : fs::file_size(files_[1], ec);
        if (ec) throw disc;
        const Bytes head = load(0, 0, 8);
        const uint32_t have = u32(&head[4]);
        if (std::memcmp(head.data(), "AFS\0", 4) != 0 || have == 0 || have > kMaxCount) throw disc;
        const Bytes old = load(0, 8, size_t(have) * 8);
        if (modSize < 16) throw bad;
        const Bytes top = load(1, 0, 16);
        const uint32_t total = u32(&top[8]), n = u32(&top[12]);
        if (std::memcmp(top.data(), "PES6IMG1", 8) != 0 || total < have || total > kMaxCount || n > total || modSize < 16 + uint64_t(n) * 12) throw bad;
        const Bytes list = load(1, 16, size_t(n) * 12);
        table_.assign(sectors(16 + uint64_t(total) * 8), 0);
        std::memcpy(table_.data(), "AFS", 3);
        put32(&table_[4], total);
        uint64_t at = total == have ? u32(&old[0]) : table_.size();  // con la misma cantidad, el primero sigue donde estaba
        if (at < table_.size()) throw disc;
        for (uint32_t i = 0, k = 0; i < total; ++i) {
            const bool mine = k < n && u32(&list[12 * k]) == i;
            if (!mine && i >= have) throw bad;  // un archivo nuevo sin contenido
            const uint8_t *e = mine ? &list[12 * k] + 4 : &old[8 * size_t(i)];
            const uint64_t from = u32(e), size = u32(e + 4);
            if (from + size > (mine ? modSize : discSize)) throw mine ? bad : disc;
            k += mine;
            put32(&table_[8 + 8 * size_t(i)], uint32_t(at));
            put32(&table_[12 + 8 * size_t(i)], uint32_t(size));
            if (!pieces_.empty() && pieces_.back().file == int(mine) && pieces_.back().from + (at - pieces_.back().at) == from) pieces_.back().size = at + size - pieces_.back().at;
            else if (size) pieces_.push_back({at, size, from, int(mine)});
            at += sectors(size);
            if (at > UINT32_MAX) throw bad;
            if (i + 1 == total && k != n) throw bad;  // repetidos, sin orden o fuera de la lista
        }
        size_ = at;
    }

    uint64_t size() const { return size_; }

    bool read(uint64_t offset, uint8_t *dst, size_t count) const {
        std::memset(dst, 0, count);
        const uint64_t end = offset + count;
        if (offset < table_.size()) std::memcpy(dst, &table_[offset], size_t(std::min<uint64_t>(end, table_.size()) - offset));
        auto p = std::upper_bound(pieces_.begin(), pieces_.end(), offset, [](uint64_t v, const Piece &q) { return v < q.at; });
        if (p != pieces_.begin()) --p;
        for (; p != pieces_.end() && p->at < end; ++p) {
            const uint64_t a = std::max(offset, p->at), b = std::min(end, p->at + p->size);
            if (a >= b) continue;
            std::ifstream f(files_[p->file], std::ios::binary);
            f.seekg(std::streamoff(p->from + (a - p->at)));
            if (!f.read(reinterpret_cast<char *>(dst + (a - offset)), std::streamsize(b - a))) return false;
        }
        return true;
    }

private:
    static constexpr uint32_t kMaxCount = 65535;
    struct Piece { uint64_t at, size, from; int file; };
    static uint64_t sectors(uint64_t n) { return (n + 2047) / 2048 * 2048; }
    Bytes load(int file, uint64_t from, size_t n) const {
        Bytes b(n);
        std::ifstream f(files_[file], std::ios::binary);
        f.seekg(std::streamoff(from));
        if (!f.read(reinterpret_cast<char *>(b.data()), std::streamsize(n))) throw std::runtime_error("no se pudo leer " + files_[file].filename().string());
        return b;
    }
    fs::path files_[2];
    Bytes table_;
    std::vector<Piece> pieces_;
    uint64_t size_ = 0;
};

// programa.bin: "PES6EXE1" y registros {u32 dirección, u32 largo, u32 crc32 de lo que había, bytes}. Solo datos: el código ya está recompilado.
// Comprueba todo antes de escribir: o entran todos los cambios o ninguno.
inline void patchProgram(uint8_t *ram, const Bytes &changes) {
    constexpr uint32_t kData = 0x380000, kEnd = 0x3E9F00;  // zona de datos de SLES_542.03
    const std::runtime_error bad("programa.bin está dañado");
    if (changes.size() < 8 || std::memcmp(changes.data(), "PES6EXE1", 8) != 0) throw bad;
    for (const bool write : {false, true})
        for (size_t at = 8; at < changes.size();) {
            if (changes.size() - at < 12) throw bad;
            const uint32_t to = u32(&changes[at]), n = u32(&changes[at + 4]), was = u32(&changes[at + 8]);
            at += 12;
            if (n > changes.size() - at || to < kData || to > kEnd || n > kEnd - to) throw bad;
            if (write) std::memcpy(ram + to, &changes[at], n);
            else if (crc32(0, ram + to, n) != was) throw std::runtime_error("el ejecutable no es el de este mod");
            at += n;
        }
}

// Dónde deja el juego cada parte de la partida de opciones (tools/pes6_ram_map.py). El partido online no lee tarjetas: los mismos cambios
// se escriben aquí. shortcut: direcciones fijas de SLES-54203, el único disco que acepta la app.
struct Place { uint32_t at, size, ram; };
inline const std::vector<Place> kPlaces = {{9544, 1160964, 0x1836FEC}};  // la partida entera está desde 0x1834AA4, en el mismo orden

// Comprueba todo antes de escribir: o entran todos los cambios o ninguno, y así los dos teléfonos quedan iguales.
inline void patchMemory(uint8_t *ram, const Bytes &changes, const std::vector<Place> &places) {
    if (changes.size() < 8 || std::memcmp(changes.data(), "PES6MOD1", 8) != 0) throw std::runtime_error("partida.bin no es de un mod");
    for (const bool write : {false, true})
        for (size_t at = 8; at < changes.size();) {
            if (changes.size() - at < 8) throw std::runtime_error("partida.bin está cortado");
            uint32_t to = u32(&changes[at]), n = u32(&changes[at + 4]);
            at += 8;
            if (n > changes.size() - at) throw std::runtime_error("partida.bin está cortado");
            while (n) {  // un cambio puede cruzar de un tramo al siguiente
                const auto p = std::find_if(places.begin(), places.end(), [&](const Place &q) { return to >= q.at && to - q.at < q.size; });
                if (p == places.end()) throw std::runtime_error("un cambio del mod no tiene lugar en la memoria");
                const uint32_t k = std::min(n, p->size - (to - p->at));
                if (write) std::memcpy(ram + p->ram + (to - p->at), &changes[at], k);
                to += k, n -= k, at += k;
            }
        }
}

// Un proceso a la vez en la carpeta del mod: dos que lo aplicaban juntos por primera vez se pisaban. Donde no hay flock, sigue sin esperar.
struct Turn {
    int fd;
    explicit Turn(const fs::path &p) : fd(::open(p.c_str(), O_CREAT | O_RDWR | O_CLOEXEC, 0644)) { if (fd >= 0) ::flock(fd, LOCK_EX); }
    ~Turn() { if (fd >= 0) ::close(fd); }
    Turn(const Turn &) = delete;
    Turn &operator=(const Turn &) = delete;
};

// Deja lista la tarjeta del mod. Con más de un .zip usa el primero por nombre. Si algo falla, el juego abre sin mod y `error` dice por qué.
inline Active prepare(const fs::path &disc, const fs::path &folder) {
    Active a;
    std::error_code ec;
    std::vector<fs::path> zips;
    for (const auto &e : fs::directory_iterator(folder, ec)) {
        std::string ext = e.path().extension().string();
        std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return char(::tolower(c)); });
        if (ext == ".zip" && e.is_regular_file(ec) && e.path().filename().string()[0] != '.') zips.push_back(e.path());
    }
    if (zips.empty()) return a;
    const fs::path zip = *std::min_element(zips.begin(), zips.end());
    a.name = zip.stem().string();
    try {
        if (fs::file_size(zip) > kMaxFile) throw std::runtime_error("el .zip es demasiado grande");
        const Bytes raw = readFile(zip);
        const fs::path home = disc / "mods" / a.name, card = home / "mc0", mine = card / kSave / kSave, normal = disc / "mc0" / kSave / kSave,
                       mark = home / "aplicado.txt", images = home / "imagenes.bin", program = home / "programa.bin", data = home / "partida.bin";
        const std::string id = std::to_string(crc32(0, raw.data(), uInt(raw.size()))) + "-" + std::to_string(raw.size());
        fs::create_directories(home);
        const Turn turn(home / "turno");
        std::string have;
        std::getline(std::ifstream(mark), have);
        if (have != id || !fs::exists(mine)) {  // solo entonces se descomprime: con caras y camisetas son decenas de MB
            const auto files = unzip(raw);
            const auto info = files.find("mod.txt"), changes = files.find("partida.bin");
            if (info == files.end() || changes == files.end()) throw std::runtime_error("al .zip le falta mod.txt o partida.bin");
            const std::string text(info->second.begin(), info->second.end());
            if (("\n" + text + "\n").find("\nformato=1\n") == std::string::npos) throw std::runtime_error("el mod es de otra versión de la app");
            fs::create_directories(card);
            fs::create_directories(home / "mc1");
            // shortcut: un .zip nuevo parte otra vez de la partida normal; las opciones cambiadas con el mod anterior se pierden, las ligas no.
            const bool own = fs::exists(normal);
            const auto base = files.find(std::string("base/") + kSave);  // partida en blanco para quien nunca guardó opciones
            const fs::path from = own ? normal : mine;
            if (own || base != files.end() || fs::exists(from)) {  // sin nada de eso, el juego crea la suya aquí y el mod entra en el próximo arranque
                const Bytes save = patched(!own && base != files.end() ? base->second : readFile(from), changes->second, saveKey(disc));
                if (own) fs::copy(from.parent_path(), mine.parent_path(), fs::copy_options::recursive | fs::copy_options::overwrite_existing);
                fs::create_directories(mine.parent_path());
                if (!own)
                    for (const char *icon : {"icon.sys", "icon_view"})
                        if (const auto f = files.find(std::string("base/") + icon); f != files.end()) writeFile(mine.parent_path() / icon, f->second);
                fs::remove(mark);  // si se corta a medias, el próximo arranque lo hace todo de nuevo
                for (const fs::path &p : {images, program, data}) {
                    const auto f = files.find(p.filename().string());
                    if (f != files.end()) writeFile(p, f->second);
                    else fs::remove(p);
                }
                writeFile(mine, save);
                writeFile(mark, Bytes(id.begin(), id.end()));
                have = id;
            }
        }
        if (have == id) {
            if (!fs::exists(data)) {  // aplicado por una versión anterior, que no lo guardaba
                const auto files = unzip(raw);
                if (const auto f = files.find("partida.bin"); f != files.end()) writeFile(data, f->second);
            }
            a.id = id, a.changes = data;
            if (fs::exists(images)) a.images = images;
            if (fs::exists(program)) a.program = program;
        }
        a.card = card;
    } catch (const std::exception &e) {
        a.error = e.what();
    }
    return a;
}

}  // namespace pes6::mods

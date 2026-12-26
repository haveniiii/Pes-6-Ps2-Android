// Carpeta "mods": un .zip con cambios propios para la partida de opciones, que es donde el juego guarda jugadores, plantillas,
// formaciones, clubes y camisetas. Se aplican sobre una copia en una tarjeta de memoria propia del mod: el disco y la tarjeta
// normal no se tocan, y al quitar el .zip el juego vuelve a la de siempre. El online no lee tarjetas, así que ahí no participa.
//   mod.txt      nombre=..., formato=1
//   partida.bin  "PES6MOD1" y registros {u32 posición, u32 largo, bytes} sobre la partida ya descifrada
//   base/        opcional: partida de opciones en blanco y sus íconos, por si no hay ninguna guardada
#pragma once
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>
#include <zlib.h>

namespace pes6::mods {

namespace fs = std::filesystem;
using Bytes = std::vector<uint8_t>;

constexpr const char *kSave = "BESLES-54203PES6OPT";
constexpr size_t kSaveSize = 1191936, kKeySize = 446, kMaxFile = 16u << 20;
struct Block { uint32_t at, size; };  // cada uno con su suma 8 bytes antes
constexpr Block kBlocks[] = {{5144, 1268}, {9544, 4730}, {14288, 22816}, {37116, 620000}, {657956, 93501}, {751472, 12320},
                             {763804, 147328}, {911144, 259364}, {1170520, 21032}};

struct Active {
    fs::path card;      // tarjeta 1 que debe usar el juego; vacía sin mod
    std::string name, error;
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
        const auto files = unzip(raw);
        const auto info = files.find("mod.txt"), changes = files.find("partida.bin");
        if (info == files.end() || changes == files.end()) throw std::runtime_error("al .zip le falta mod.txt o partida.bin");
        const std::string text(info->second.begin(), info->second.end());
        if (("\n" + text + "\n").find("\nformato=1\n") == std::string::npos) throw std::runtime_error("el mod es de otra versión de la app");
        const fs::path home = disc / "mods" / a.name, card = home / "mc0", mine = card / kSave / kSave, normal = disc / "mc0" / kSave / kSave,
                       mark = home / "aplicado.txt";
        const std::string id = std::to_string(crc32(0, raw.data(), uInt(raw.size()))) + "-" + std::to_string(raw.size());
        fs::create_directories(card);
        fs::create_directories(home / "mc1");
        std::string have;
        std::getline(std::ifstream(mark), have);
        if (have != id || !fs::exists(mine)) {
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
                writeFile(mine, save);
                writeFile(mark, Bytes(id.begin(), id.end()));
            }
        }
        a.card = card;
    } catch (const std::exception &e) {
        a.error = e.what();
    }
    return a;
}

}  // namespace pes6::mods

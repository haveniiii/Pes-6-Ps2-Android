// Extracción del ISO de PES6 a una carpeta, como tools/extract_disc.py pero sin overlays: el runtime sirve
// cdrom0:\ desde la carpeta del ELF y no lee los overlays (van recompilados en el binario).
#pragma once
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace pes6iso {

constexpr uint32_t kSector = 2048;

inline uint32_t le32(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | uint32_t(p[3]) << 24; }

// Copia [lba*2048, +size) del ISO a `out`.
inline bool copyExtent(std::ifstream &iso, uint32_t lba, uint32_t size, const std::filesystem::path &out) {
    std::ofstream o(out, std::ios::binary | std::ios::trunc);
    if (!o) return false;
    std::vector<char> buf(4u << 20);
    iso.seekg(uint64_t(lba) * kSector);
    for (uint32_t left = size; left;) {
        const uint32_t n = std::min<uint32_t>(left, uint32_t(buf.size()));
        if (!iso.read(buf.data(), n) || !o.write(buf.data(), n)) return false;
        left -= n;
    }
    return bool(o);
}

inline bool extractDir(std::ifstream &iso, uint32_t lba, uint32_t size, const std::filesystem::path &dir, int depth) {
    if (depth > 8) return false;
    std::filesystem::create_directories(dir);
    std::vector<uint8_t> data(size);
    iso.seekg(uint64_t(lba) * kSector);
    if (!iso.read(reinterpret_cast<char *>(data.data()), size)) return false;
    for (uint32_t off = 0; off < size;) {
        const uint8_t len = data[off];
        if (len == 0) { off = (off / kSector + 1) * kSector; continue; }  // los registros no cruzan sectores
        if (len < 34 || off + len > size) return false;
        const uint8_t *r = &data[off];
        const uint8_t nameLen = r[32];
        std::string name(reinterpret_cast<const char *>(r + 33), nameLen);
        off += len;
        if (nameLen == 1 && (name[0] == 0 || name[0] == 1)) continue;  // . y ..
        if (auto semi = name.find(';'); semi != std::string::npos) name.resize(semi);
        if (name.empty() || name.find('/') != std::string::npos || name == "." || name == "..") return false;
        const bool isDir = r[25] & 2;
        const bool ok = isDir ? extractDir(iso, le32(r + 2), le32(r + 10), dir / name, depth + 1)
                              : copyExtent(iso, le32(r + 2), le32(r + 10), dir / name);
        if (!ok) return false;
    }
    return true;
}

// PT_LOAD vacíos por encima de los 32 MB -> PT_NULL (ver ram_safe_elf en tools/extract_disc.py).
inline bool ramSafeElf(const std::filesystem::path &elf) {
    std::fstream f(elf, std::ios::binary | std::ios::in | std::ios::out);
    uint8_t h[52];
    if (!f.read(reinterpret_cast<char *>(h), sizeof h) || std::memcmp(h, "\x7f" "ELF", 4) != 0) return false;
    const uint32_t phoff = le32(h + 28);
    const uint16_t phentsize = h[42] | h[43] << 8, phnum = h[44] | h[45] << 8;
    for (uint16_t i = 0; i < phnum; ++i) {
        uint8_t ph[24];
        f.seekg(phoff + i * phentsize);
        if (!f.read(reinterpret_cast<char *>(ph), sizeof ph)) return false;
        if (le32(ph) == 1 && uint64_t(le32(ph + 8)) + le32(ph + 20) > 0x02000000u) {
            if (le32(ph + 16) != 0) return false;  // datos fuera de la RAM: no es la build esperada
            const uint8_t null[4] = {};
            f.seekp(phoff + i * phentsize);
            f.write(reinterpret_cast<const char *>(null), 4);
        }
    }
    return bool(f);
}

// Extrae todo el ISO a `outDir` y deja el ELF listo para el runtime.
inline bool extractIso(const std::filesystem::path &isoPath, const std::filesystem::path &outDir,
                       const char *elfName = "SLES_542.03") {
    std::ifstream iso(isoPath, std::ios::binary);
    uint8_t pvd[kSector];
    iso.seekg(16 * kSector);
    if (!iso.read(reinterpret_cast<char *>(pvd), kSector) || pvd[0] != 1 || std::memcmp(pvd + 1, "CD001", 5) != 0)
        return false;
    const uint8_t *root = pvd + 156;
    return extractDir(iso, le32(root + 2), le32(root + 10), outDir, 0) && ramSafeElf(outDir / elfName);
}

}  // namespace pes6iso

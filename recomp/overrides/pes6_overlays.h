// Overlays MWo3 de PES6 sobre el despachador de PS2Recomp (que no tiene "unregister").
// Cada overlay recompilado aporta una tabla estática pes6_ovl_image_<id> (la genera
// recomp/build_overlays.py). Al activar un id, las direcciones de la imagen saliente que
// solapan pasan a `trap` y se registran las de la entrante.
#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <vector>

struct R5900Context;
class PS2Runtime;

namespace pes6 {

// Mismo tipo que PS2Runtime::RecompiledFunction.
using GuestFn = void (*)(uint8_t *, R5900Context *, PS2Runtime *);

struct OvlFn {
    uint32_t addr;
    GuestFn fn;
};

struct OvlImage {
    uint32_t id;
    uint32_t lo;  // load (cabecera incluida)
    uint32_t hi;  // load + 0x40 + text + data + bss (exclusivo)
    const OvlFn *fns;
    size_t count;
};

struct HeaderInfo {
    uint32_t id;
    uint32_t load;
};

// Lee la cabecera MWo3 en `addr` de la RAM emulada (32 MB; los espejos 0x2000_0000 y
// 0x3000_0000 se pliegan). false si no hay magic o la cabecera no cabe en la RAM.
bool read_overlay_header(const uint8_t *rdram, uint32_t addr, HeaderInfo *out);

class OverlayManager {
public:
    using Register = std::function<void(uint32_t, GuestFn)>;

    OverlayManager(Register reg, GuestFn trap);

    void add(const OvlImage *img);               // id duplicado -> std::invalid_argument
    bool activate(uint32_t id);                  // id desconocido -> false
    const OvlImage *activeAt(uint32_t addr) const;
    const OvlImage *find(uint32_t id) const;
    // Savestate: activos en orden. restore() los desactiva todos y activa `ids` en ese orden; false si
    // alguno es desconocido.
    std::vector<uint32_t> activeIds() const;
    bool restore(const std::vector<uint32_t> &ids);

private:
    Register reg_;
    GuestFn trap_;
    std::vector<const OvlImage *> images_;
    std::vector<const OvlImage *> active_;
};

}  // namespace pes6

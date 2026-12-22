#include "pes6_overlays.h"

#include <algorithm>
#include <cstring>
#include <stdexcept>
#include <string>

namespace pes6 {

bool read_overlay_header(const uint8_t *rdram, uint32_t addr, HeaderInfo *out) {
    constexpr uint32_t kRamMask = (32u << 20) - 1u;  // = PS2_RAM_MASK
    const uint32_t a = addr & kRamMask;
    if (a + 0x40u > kRamMask + 1u) return false;
    if (std::memcmp(rdram + a, "MWo3", 4) != 0) return false;
    std::memcpy(&out->id, rdram + a + 4, 4);
    std::memcpy(&out->load, rdram + a + 8, 4);
    return true;
}

OverlayManager::OverlayManager(Register reg, GuestFn trap) : reg_(std::move(reg)), trap_(trap) {}

void OverlayManager::add(const OvlImage *img) {
    if (find(img->id))
        throw std::invalid_argument("overlay id duplicado: " + std::to_string(img->id));
    images_.push_back(img);
}

const OvlImage *OverlayManager::find(uint32_t id) const {
    for (const OvlImage *i : images_)
        if (i->id == id) return i;
    return nullptr;
}

bool OverlayManager::activate(uint32_t id) {
    const OvlImage *in = find(id);
    if (!in) return false;
    if (std::find(active_.begin(), active_.end(), in) != active_.end()) return true;

    for (auto it = active_.begin(); it != active_.end();) {
        const OvlImage *out = *it;
        if (out->lo < in->hi && in->lo < out->hi) {  // solapan
            for (size_t k = 0; k < out->count; ++k) reg_(out->fns[k].addr, trap_);
            it = active_.erase(it);
        } else {
            ++it;
        }
    }
    for (size_t k = 0; k < in->count; ++k) reg_(in->fns[k].addr, in->fns[k].fn);
    active_.push_back(in);
    return true;
}

std::vector<uint32_t> OverlayManager::activeIds() const {
    std::vector<uint32_t> ids;
    for (const OvlImage *i : active_) ids.push_back(i->id);
    return ids;
}

bool OverlayManager::restore(const std::vector<uint32_t> &ids) {
    for (const OvlImage *out : active_)
        for (size_t k = 0; k < out->count; ++k) reg_(out->fns[k].addr, trap_);
    active_.clear();
    for (uint32_t id : ids)
        if (!activate(id)) return false;
    return true;
}

const OvlImage *OverlayManager::activeAt(uint32_t addr) const {
    for (const OvlImage *i : active_)
        if (i->lo <= addr && addr < i->hi) return i;
    return nullptr;
}

}  // namespace pes6

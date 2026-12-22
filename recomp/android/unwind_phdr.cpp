// Linked with -Wl,--wrap=dl_iterate_phdr and the static STL (ANDROID_STL=c++_static), so the unwinder inside
// libmain.so calls this. Android's libunwind looks up every frame with dl_iterate_phdr, which walks all the
// libraries of the process (hundreds in an app); the scheduler switches guest threads by throwing through the
// recompiled code, and that walk was ~5 % of the game thread on the phone. Almost every frame is in libmain.so:
// offer it first and stop there when the callback finds the frame; anything else goes to the real walk.
#include <link.h>

#include <cstdint>
#include <mutex>

extern "C" int __real_dl_iterate_phdr(int (*callback)(dl_phdr_info *, size_t, void *), void *data);

namespace
{
dl_phdr_info g_self{};
bool g_haveSelf = false;

int findSelf(dl_phdr_info *info, size_t, void *)
{
    const auto here = reinterpret_cast<uintptr_t>(&findSelf);
    for (int i = 0; i < info->dlpi_phnum; ++i)
    {
        const ElfW(Phdr) &ph = info->dlpi_phdr[i];
        const uintptr_t start = info->dlpi_addr + ph.p_vaddr;
        if (ph.p_type == PT_LOAD && here >= start && here < start + ph.p_memsz)
        {
            g_self = *info;
            g_haveSelf = true;
            return 1;
        }
    }
    return 0;
}
} // namespace

extern "C" int __wrap_dl_iterate_phdr(int (*callback)(dl_phdr_info *, size_t, void *), void *data)
{
    static std::once_flag once;
    std::call_once(once, [] { __real_dl_iterate_phdr(findSelf, nullptr); });
    if (g_haveSelf)
    {
        dl_phdr_info self = g_self; // the callback may write through the pointer
        if (const int r = callback(&self, sizeof(self), data))
            return r;
    }
    return __real_dl_iterate_phdr(callback, data);
}

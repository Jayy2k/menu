#include "hook.h"
#include <string.h>
#include <orbis/libkernel.h>

void* Hook_AllocExec(uint32_t size)
{
    void* addr = nullptr;
    if (sceKernelMapNamedFlexibleMemory(&addr, (size + 0xFFF) & ~0xFFF,
            PROT_READ | PROT_WRITE | PROT_EXEC,
            MAP_ANONYMOUS | MAP_PRIVATE, "menu-tramp") != 0)
        return nullptr;
    memset(addr, 0xCC, size);
    return addr;
}

// Naive 14-byte absolute detour: jmp qword ptr [rip+0] / .quad dest
bool Hook_Install(void* target, void* detour, void** original)
{
    uint8_t* t = (uint8_t*)target;
    uint8_t saved[32];
    memcpy(saved, t, 32);

    // bail if a relative call/jmp sits inside the bytes we displace
    for (int i = 0; i < 24; i++)
        if (saved[i] == 0xE8 || saved[i] == 0xE9 || saved[i] == 0xEB)
            return false;

    uint8_t* tramp = (uint8_t*)Hook_AllocExec(64);
    if (!tramp) return false;

    memcpy(tramp, saved, 24);
    tramp[24] = 0xFF; tramp[25] = 0x25;
    memset(tramp + 26, 0, 4);
    uint64_t back = (uint64_t)(t + 24);
    memcpy(tramp + 30, &back, 8);
    *original = tramp;

    uint8_t patch[24];
    memset(patch, 0x90, sizeof(patch));
    patch[0] = 0xFF; patch[1] = 0x25;
    uint64_t d = (uint64_t)detour;
    memcpy(patch + 6, &d, 8);

    void* page = (void*)((uint64_t)t & ~0xFFF);
    sceKernelMprotect(page, 0x2000, PROT_READ | PROT_WRITE | PROT_EXEC);
    memcpy(t, patch, sizeof(patch));
    __builtin___clear_cache((char*)t, (char*)t + sizeof(patch));
    sceKernelMprotect(page, 0x2000, PROT_READ | PROT_EXEC);
    return true;
}
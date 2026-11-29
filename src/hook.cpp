#include "hook.h"
#include <string.h>
#include <orbis/libkernel.h>
#include "sysdefs.h"

static const int kJmpLen   = 14;  // FF 25 00 00 00 00 + 8-byte absolute address
static const int kMaxHooks = 8;

struct HookRec {
    void*   target;
    uint8_t orig[32];
    int     len;
};
static HookRec g_hooks[kMaxHooks];

void* Hook_AllocExec(uint32_t size)
{
    uint32_t len = (size + 0xFFF) & ~0xFFFu;
    void* addr = nullptr;
    if (sceKernelMapNamedFlexibleMemory(&addr, len,
            PROT_READ | PROT_WRITE | PROT_EXEC,
            MAP_ANONYMOUS | MAP_PRIVATE, "menu-tramp") != 0)
        return nullptr;
    memset(addr, 0xCC, len);
    return addr;
}

// ---- minimal x86-64 length decoder (common prologue instructions only) ----
// Returns 0 for anything unknown or position-dependent (relative branches,
// RIP-relative operands, ret, syscall). The caller then refuses to hook.

static int ModRMLen(const uint8_t* p)
{
    uint8_t modrm = p[0];
    uint8_t mod = modrm >> 6;
    uint8_t rm  = modrm & 7;
    if (mod == 3) return 1;

    int len = 1;
    if (rm == 4) {                                   // SIB byte follows
        uint8_t sib = p[1];
        len++;
        if (mod == 0 && (sib & 7) == 5) len += 4;    // disp32, no base
    } else if (mod == 0 && rm == 5) {
        return 0;                                    // RIP-relative: can't relocate
    }
    if (mod == 1) len += 1;
    else if (mod == 2) len += 4;
    return len;
}

static int InsnLen(const uint8_t* p)
{
    int i = 0;
    bool opsize = false;
    bool rexw = false;

    while (p[i] == 0x66 || p[i] == 0xF2 || p[i] == 0xF3) {
        if (p[i] == 0x66) opsize = true;
        i++;
    }
    if ((p[i] & 0xF0) == 0x40) {
        rexw = (p[i] & 8) != 0;
        i++;
    }

    uint8_t op = p[i++];
    int m;

    if (op >= 0x50 && op <= 0x5F) return i;          // push/pop r64
    if (op == 0x90) return i;                        // nop
    if (op == 0x6A) return i + 1;                    // push imm8
    if (op == 0x68) return i + 4;                    // push imm32
    if (op >= 0xB8 && op <= 0xBF)                    // mov r, imm
        return i + (rexw ? 8 : (opsize ? 2 : 4));

    switch (op) {
    case 0x01: case 0x03: case 0x09: case 0x0B:
    case 0x21: case 0x23: case 0x29: case 0x2B:
    case 0x31: case 0x33: case 0x39: case 0x3B:
    case 0x84: case 0x85: case 0x88: case 0x89:
    case 0x8A: case 0x8B: case 0x8D:
        m = ModRMLen(p + i);
        return m ? i + m : 0;
    case 0x83:                                       // group1 r/m, imm8
        m = ModRMLen(p + i);
        return m ? i + m + 1 : 0;
    case 0x81:                                       // group1 r/m, imm32
    case 0xC7:                                       // mov r/m, imm32
        m = ModRMLen(p + i);
        return m ? i + m + (opsize ? 2 : 4) : 0;
    case 0x0F:
        op = p[i++];
        if (op == 0x1F || op == 0xB6 || op == 0xB7 || op == 0xBE || op == 0xBF) {
            m = ModRMLen(p + i);
            return m ? i + m : 0;
        }
        return 0;
    }
    return 0;
}

static void WriteAbsJmp(uint8_t* dst, const void* addr)
{
    dst[0] = 0xFF;
    dst[1] = 0x25;
    dst[2] = dst[3] = dst[4] = dst[5] = 0;           // disp32 = 0 -> address follows
    uint64_t a = (uint64_t)addr;
    memcpy(dst + 6, &a, 8);
}

bool Hook_Install(void* target, void* detour, void** original)
{
    if (!target || !detour || !original) return false;

    uint8_t* t = (uint8_t*)target;
    uint8_t saved[32];
    memcpy(saved, t, sizeof(saved));

    // Displace whole instructions only, covering at least kJmpLen bytes.
    int n = 0;
    while (n < kJmpLen) {
        int l = InsnLen(saved + n);
        if (!l) return false;
        n += l;
    }

    int slot = -1;
    for (int i = 0; i < kMaxHooks; i++)
        if (!g_hooks[i].target) { slot = i; break; }
    if (slot < 0) return false;

    uint8_t* tramp = (uint8_t*)Hook_AllocExec(64);
    if (!tramp) return false;

    memcpy(tramp, saved, n);
    WriteAbsJmp(tramp + n, t + n);

    uint8_t patch[32];
    memset(patch, 0x90, sizeof(patch));
    WriteAbsJmp(patch, detour);

    uintptr_t start = (uintptr_t)t & ~(uintptr_t)0xFFF;
    uintptr_t end   = ((uintptr_t)t + n + 0xFFF) & ~(uintptr_t)0xFFF;
    size_t span = end - start;

    if (sceKernelMprotect((void*)start, span, PROT_READ | PROT_WRITE | PROT_EXEC) != 0)
        return false;
    memcpy(t, patch, n);
    sceKernelMprotect((void*)start, span, PROT_READ | PROT_EXEC);

    g_hooks[slot].target = target;
    memcpy(g_hooks[slot].orig, saved, n);
    g_hooks[slot].len = n;

    *original = tramp;
    return true;
}

void Hook_Remove(void* target)
{
    if (!target) return;
    for (int i = 0; i < kMaxHooks; i++) {
        if (g_hooks[i].target != target) continue;

        uint8_t* t = (uint8_t*)target;
        int n = g_hooks[i].len;
        uintptr_t start = (uintptr_t)t & ~(uintptr_t)0xFFF;
        uintptr_t end   = ((uintptr_t)t + n + 0xFFF) & ~(uintptr_t)0xFFF;
        size_t span = end - start;

        if (sceKernelMprotect((void*)start, span, PROT_READ | PROT_WRITE | PROT_EXEC) == 0) {
            memcpy(t, g_hooks[i].orig, n);
            sceKernelMprotect((void*)start, span, PROT_READ | PROT_EXEC);
        }
        g_hooks[i].target = nullptr;   // trampoline is left mapped on purpose
        return;
    }
}
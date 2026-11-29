#include "hook.h"
#include <string.h>
#include <orbis/libkernel.h>
#include "sysdefs.h"

static const int kJmpLen   = 14;
static const int kMaxHooks = 8;

struct HookRec {
    void*   target;
    uint8_t orig[32];
    int     len;
};
static HookRec g_hooks[kMaxHooks];

// Diagnostics: last failure code and the target's first bytes.
// 1 bad args, 2 already hooked, 3 unsupported prologue, 4 no free slot,
// 5 no executable memory, 6 cannot make library code writable.
int     g_hookErr = 0;
uint8_t g_hookBytes[8] = {0};

// 4 KB of executable space inside this PRX for trampolines.
extern "C" __attribute__((naked, noinline, used, aligned(4096)))
void MenuTrampPool()
{
    __asm__ volatile(".fill 4096, 1, 0xCC");
}

static uint32_t g_poolUsed   = 0;
static bool     g_poolReady  = false;
static bool     g_poolFailed = false;

void* Hook_AllocExec(uint32_t size)
{
    uint32_t need = (size + 15) & ~15u;

    if (!g_poolFailed) {
        uint8_t* pool = (uint8_t*)&MenuTrampPool;

        if (!g_poolReady) {
            if (sceKernelMprotect(pool, 4096,
                    PROT_READ | PROT_WRITE | PROT_EXEC) == 0)
                g_poolReady = true;
            else
                g_poolFailed = true;
        }

        if (g_poolReady && g_poolUsed + need <= 4096) {
            void* r = pool + g_poolUsed;
            g_poolUsed += need;
            return r;
        }
    }

    // Fallback: flexible memory.
    uint32_t len = (size + 0xFFF) & ~0xFFFu;
    void* addr = nullptr;

    if (sceKernelMapNamedFlexibleMemory(&addr, len,
            PROT_READ | PROT_WRITE | PROT_EXEC, 0, "menu-tramp") != 0) {
        addr = nullptr;
        if (sceKernelMapNamedFlexibleMemory(&addr, len,
                PROT_READ | PROT_WRITE | PROT_EXEC,
                MAP_ANONYMOUS | MAP_PRIVATE, "menu-tramp") != 0)
            return nullptr;
    }

    memset(addr, 0xCC, len);
    return addr;
}

static int ModRMLen(const uint8_t* p)
{
    uint8_t modrm = p[0];
    uint8_t mod = modrm >> 6;
    uint8_t rm  = modrm & 7;
    if (mod == 3) return 1;

    int len = 1;
    if (rm == 4) {
        uint8_t sib = p[1];
        len++;
        if (mod == 0 && (sib & 7) == 5) len += 4;
    } else if (mod == 0 && rm == 5) {
        return 0;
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

    if (op >= 0x50 && op <= 0x5F) return i;
    if (op == 0x90) return i;
    if (op == 0x6A) return i + 1;
    if (op == 0x68) return i + 4;
    if (op >= 0xB8 && op <= 0xBF)
        return i + (rexw ? 8 : (opsize ? 2 : 4));

    switch (op) {
    case 0x01: case 0x03: case 0x09: case 0x0B:
    case 0x21: case 0x23: case 0x29: case 0x2B:
    case 0x31: case 0x33: case 0x39: case 0x3B:
    case 0x84: case 0x85: case 0x88: case 0x89:
    case 0x8A: case 0x8B: case 0x8D:
        m = ModRMLen(p + i);
        return m ? i + m : 0;
    case 0x83:
        m = ModRMLen(p + i);
        return m ? i + m + 1 : 0;
    case 0x81:
    case 0xC7:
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
    dst[2] = dst[3] = dst[4] = dst[5] = 0;
    uint64_t a = (uint64_t)addr;
    memcpy(dst + 6, &a, 8);
}

bool Hook_Install(void* target, void* detour, void** original)
{
    g_hookErr = 0;

    if (!target || !detour || !original) { g_hookErr = 1; return false; }

    for (int i = 0; i < kMaxHooks; i++)
        if (g_hooks[i].target == target) { g_hookErr = 2; return false; }

    uint8_t* t = (uint8_t*)target;
    uint8_t saved[32];
    memcpy(saved, t, sizeof(saved));
    memcpy(g_hookBytes, saved, sizeof(g_hookBytes));

    int n = 0;
    while (n < kJmpLen) {
        int l = InsnLen(saved + n);
        if (!l) { g_hookErr = 3; return false; }
        n += l;
    }

    int slot = -1;
    for (int i = 0; i < kMaxHooks; i++)
        if (!g_hooks[i].target) { slot = i; break; }
    if (slot < 0) { g_hookErr = 4; return false; }

    uint8_t* tramp = (uint8_t*)Hook_AllocExec(64);
    if (!tramp) { g_hookErr = 5; return false; }

    memcpy(tramp, saved, n);
    WriteAbsJmp(tramp + n, t + n);

    uint8_t patch[32];
    memset(patch, 0x90, sizeof(patch));
    WriteAbsJmp(patch, detour);

    uintptr_t start = (uintptr_t)t & ~(uintptr_t)0xFFF;
    uintptr_t end   = ((uintptr_t)t + n + 0xFFF) & ~(uintptr_t)0xFFF;
    size_t span = end - start;

    // Publish the trampoline BEFORE the target is patched.
    *original = tramp;
    __sync_synchronize();

    if (sceKernelMprotect((void*)start, span, PROT_READ | PROT_WRITE | PROT_EXEC) != 0) {
        *original = nullptr;
        g_hookErr = 6;
        return false;
    }

    // Tail first, then the 2-byte opcode last.
    memcpy(t + 2, patch + 2, n - 2);
    __sync_synchronize();

    uint16_t head;
    memcpy(&head, patch, 2);
    *(volatile uint16_t*)t = head;
    __sync_synchronize();

    sceKernelMprotect((void*)start, span, PROT_READ | PROT_EXEC);

    g_hooks[slot].target = target;
    memcpy(g_hooks[slot].orig, saved, n);
    g_hooks[slot].len = n;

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
        g_hooks[i].target = nullptr;
        return;
    }
}

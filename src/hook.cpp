// src/hook.cpp
// NOT COMPILED.
// Detour API VERIFIED against GoldHEN_Plugins_SDK/include/Detour.h.
#include "sysdefs.h"
#include "hook.h"

HookResult Hook_Install(void* detour, uint64_t target, void* hook) {
    if (!detour || target == 0 || hook == 0) return HOOK_ERR_BAD_TARGET;

    Detour* d = (Detour*)detour;
    Detour_Construct(d, DetourMode_x64);          // returns void (VERIFIED)

    void* ret = Detour_DetourFunction(d, target, hook);

    // VERIFIED: the original is called through StubPtr (Detour_Stub macro).
    // The return value is undocumented, so it is only used to pick an error code.
    if (!d->StubPtr) {
        Detour_RestoreFunction(d);
        Detour_Destroy(d);
        return ret ? HOOK_ERR_NULL_STUB : HOOK_ERR_NULL_RET;
    }
    return HOOK_OK;
}

// ---------------------------------------------------------------------------
// Memory-query backends.
//
// sceKernelQueryMemoryProtection IS declared in <orbis/libkernel.h>:
//   int32_t sceKernelQueryMemoryProtection(void*, void**, void**, int32_t*);
// It is resolved through sceKernelDlsym anyway to avoid any link-time
// dependency on the NID stub in libkernel.a.
//
// sceKernelVirtualQuery is the cleaner alternative and its struct is now
// VERIFIED:
//   int32_t sceKernelVirtualQuery(const void*, int32_t,
//                                 OrbisKernelVirtualQueryInfo*, size_t);
//   OrbisKernelVirtualQueryInfo { void* start_addr; void* end_addr;
//                                 off_t offset; int32_t prot; int32_t mtype;
//                                 5 x unsigned:1; char name[32]; }
// It is NOT used here for the same link-time reason, but it is the better
// choice for natives_probe.cpp (batch 2) if you prefer one call to three
// out-params. Both carry the same unverified link risk.
//
// Pointer named g_queryProt, NOT sceKernelQueryMemoryProtection: a variable
// with the function's own name collides with the header declaration.
// ---------------------------------------------------------------------------
typedef int32_t (*PrxFn_QueryProt)(void* addr, void** start, void** end,
                                   int32_t* prot);

static PrxFn_QueryProt g_queryProt   = 0;
static int             g_memQueryErr = 0;

int PrxKernel_MemQueryErr() { return g_memQueryErr; }

bool PrxKernel_InitMemoryQuery() {
    if (g_queryProt) return true;
    g_memQueryErr = 0;

    void* fn = 0;
    int32_t rc = sceKernelDlsym(PRX_LIBKERNEL_HANDLE,
                                "sceKernelQueryMemoryProtection", &fn);
    if (rc != 0 || fn == 0) {
        g_memQueryErr = rc;
        return false;
    }

    g_queryProt = (PrxFn_QueryProt)fn;
    return true;
}

bool PrxKernel_QueryProt(void* addr, void** start, void** end, int32_t* prot) {
    if (!g_queryProt || !addr) return false;
    return g_queryProt(addr, start, end, prot) == 0;
}

// True when `addr` is mapped AND readable.
// VERIFIED: ORBIS_KERNEL_PROT_CPU_READ is an alias of VM_PROT_READ.
static bool Readable(const void* addr) {
    if (!addr) return false;

    void*   start = 0;
    void*   end   = 0;
    int32_t prot  = 0;

    if (!PrxKernel_QueryProt((void*)addr, &start, &end, &prot)) return false;
    if (!start || !end) return false;

    uintptr_t a = (uintptr_t)addr;
    if (a < (uintptr_t)start || a >= (uintptr_t)end) return false;

    return (prot & ORBIS_KERNEL_PROT_CPU_READ) != 0;
}

uint64_t Hook_FollowJumps(uint64_t addr, int maxHops, int* outHops) {
    if (outHops) *outHops = 0;
    uint64_t cur = addr;

    for (int hop = 0; hop < maxHops; ++hop) {
        if (!Readable((const void*)cur)) break;
        const uint8_t* p = (const uint8_t*)cur;

        if (p[0] == 0xE9) {                        // jmp rel32
            cur = cur + 5 + (int64_t)*(const int32_t*)(p + 1);
            if (outHops) *outHops = hop + 1;
            continue;
        }
        if (p[0] == 0xFF && p[1] == 0x25) {         // jmp [rip+rel32]
            uint64_t slotAddr = cur + 6 + (int64_t)*(const int32_t*)(p + 2);
            if (!Readable((const void*)slotAddr)) break;
            uint64_t dest = *(const uint64_t*)slotAddr;
            if (dest == 0) break;
            cur = dest;
            if (outHops) *outHops = hop + 1;
            continue;
        }
        break;
    }
    return cur;
}
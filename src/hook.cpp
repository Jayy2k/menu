// src/hook.cpp
// NOT COMPILED.
// Detour API VERIFIED against GoldHEN_Plugins_SDK/include/Detour.h:
//   Detour_Construct(Detour*, DetourMode) -> void
//   Detour_DetourFunction(Detour*, uint64_t, void*) -> void*
//   struct Detour { Mode; StubPtr; StubSize; FunctionPtr; TrampolinePtr;
//                   HookPtr; JumpInstructions64[14]; JumpInstructions32[5]; }
#include "sysdefs.h"
#include "hook.h"

#define HOOK_MAX_SLOTS 8

static Detour g_slots[HOOK_MAX_SLOTS];
static int    g_used[HOOK_MAX_SLOTS];
static int    g_count = 0;

int Hook_Count() { return g_count; }

HookResult Hook_Install(uint64_t target, void* hook, void** origOut) {
    if (origOut) *origOut = 0;
    if (target == 0 || hook == 0) return HOOK_ERR_BAD_TARGET;

    int slot = -1;
    for (int i = 0; i < HOOK_MAX_SLOTS; ++i) {
        if (!g_used[i]) { slot = i; break; }
    }
    if (slot < 0) return HOOK_ERR_NO_SLOT;

    Detour* d = &g_slots[slot];
    Detour_Construct(d, DetourMode_x64);   // returns void

    void* ret = Detour_DetourFunction(d, target, hook);
    if (!ret) {
        Detour_Destroy(d);
        return HOOK_ERR_NULL_RET;
    }
    if (!d->StubPtr) {
        Detour_RestoreFunction(d);
        Detour_Destroy(d);
        return HOOK_ERR_NULL_STUB;
    }

    g_used[slot] = 1;
    ++g_count;
    if (origOut) *origOut = d->StubPtr;
    return HOOK_OK;
}

// sceKernelQueryMemoryProtection arg meaning is INFERRED (D5).
static bool Readable(const void* addr) {
    void*   start = 0;
    void*   end   = 0;
    int32_t prot  = 0;
    if (sceKernelQueryMemoryProtection((void*)addr, &start, &end, &prot) != 0)
        return false;
    if (!start || !end) return false;
    uintptr_t a = (uintptr_t)addr;
    return a >= (uintptr_t)start && a < (uintptr_t)end;
}

uint64_t Hook_FollowJumps(uint64_t addr, int maxHops, int* outHops) {
    if (outHops) *outHops = 0;
    uint64_t cur = addr;

    for (int hop = 0; hop < maxHops; ++hop) {
        if (!Readable((const void*)cur)) break;
        const uint8_t* p = (const uint8_t*)cur;

        if (p[0] == 0xE9) {                       // jmp rel32
            cur = cur + 5 + (int64_t)*(const int32_t*)(p + 1);
            if (outHops) *outHops = hop + 1;
            continue;
        }
        if (p[0] == 0xFF && p[1] == 0x25) {        // jmp [rip+rel32]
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
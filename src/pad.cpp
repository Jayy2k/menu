// src/pad.cpp
// NOT COMPILED.
// OrbisPadData field names VERIFIED against include/orbis/_types/pad.h.
#include "sysdefs.h"
#include "pad.h"
#include "menu.h"
#include "intro.h"

// Layout asserts - now backed by the real header, not by memory.
static_assert(sizeof(OrbisPadData) == 120, "OrbisPadData must be 120 bytes");
static_assert(offsetof(OrbisPadData, buttons)       == 0,  "buttons @0");
static_assert(offsetof(OrbisPadData, leftStick)     == 4,  "leftStick @4");
static_assert(offsetof(OrbisPadData, rightStick)    == 6,  "rightStick @6");
static_assert(offsetof(OrbisPadData, analogButtons) == 8,  "analogButtons @8");
static_assert(offsetof(OrbisPadData, connected)     == 76, "connected @76");
static_assert(offsetof(OrbisPadData, timestamp)     == 80, "timestamp @80");

#define REPEAT_FIRST_US 350000u
#define REPEAT_RATE_US   70000u
#define DIR_MASK (PRX_PAD_UP | PRX_PAD_DOWN | PRX_PAD_LEFT | PRX_PAD_RIGHT)

static uint32_t g_prevButtons = 0;
static uint64_t g_lastTs      = 0;
static uint32_t g_suppress    = 0;
static bool     g_wasOpen     = false;
static uint32_t g_dirHeld     = 0;
static uint64_t g_dirNext     = 0;
static bool     g_swallowNext = false;

void Pad_Reset() {
    g_prevButtons = 0;
    g_lastTs      = 0;
    g_suppress    = 0;
    g_wasOpen     = false;
    g_dirHeld     = 0;
    g_dirNext     = 0;
    g_swallowNext = false;
}

static void Swallow(OrbisPadData* d) {
    d->buttons             = 0;
    d->leftStick.x         = PRX_STICK_CENTER;
    d->leftStick.y         = PRX_STICK_CENTER;
    d->rightStick.x        = PRX_STICK_CENTER;
    d->rightStick.y        = PRX_STICK_CENTER;
    d->analogButtons.l2    = 0;
    d->analogButtons.r2    = 0;
}

static void ProcessEntry(OrbisPadData* d) {
    if (!d) return;

    const uint32_t b    = d->buttons;
    const bool     open = Menu_IsOpen();

    if (open != g_wasOpen) {
        g_suppress    = b;
        g_swallowNext = true;
        g_wasOpen     = open;
        g_dirHeld     = 0;
    }

    // timestamp 0 cannot dedupe (D6).
    bool fresh = true;
    if (d->timestamp != 0) {
        if (d->timestamp == g_lastTs) fresh = false;
        else g_lastTs = d->timestamp;
    }

    uint32_t pressed = b & ~g_prevButtons;
    pressed &= ~g_suppress;
    g_suppress &= b;

    if (fresh && open && !Intro_IsActive()) {
        if (pressed) Menu_Input(pressed);

        uint64_t now  = sceKernelGetProcessTime() * PRX_TIME_UNIT_US;
        uint32_t dirs = b & DIR_MASK;

        if (pressed & DIR_MASK) {
            g_dirHeld = dirs;
            g_dirNext = now + REPEAT_FIRST_US;
        } else if (dirs == 0) {
            g_dirHeld = 0;
        } else if (dirs != g_dirHeld) {
            g_dirHeld = dirs;
            g_dirNext = now + REPEAT_FIRST_US;
        } else if (now >= g_dirNext) {
            Menu_Input(g_dirHeld);
            g_dirNext = now + REPEAT_RATE_US;
        }
    }

    if (open || g_swallowNext) {
        Swallow(d);
        g_swallowNext = false;
    }

    g_prevButtons = b;
}

void Pad_Filter(void* data) {
    ProcessEntry((OrbisPadData*)data);
}

void Pad_FilterN(void* data, int count) {
    if (!data || count <= 0) return;
    if (count > PRX_PAD_MAX_ENTRIES) count = PRX_PAD_MAX_ENTRIES;
    OrbisPadData* arr = (OrbisPadData*)data;
    for (int i = 0; i < count; ++i) ProcessEntry(&arr[i]);
}
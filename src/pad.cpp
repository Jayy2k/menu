// INPUT LAYER: turns raw pad state into "pressed" events for the menu.
#include "pad.h"
#include "menu.h"
#include <string.h>
#include <orbis/libkernel.h>

static uint32_t g_prev    = 0;
static bool     g_swallow = false;

static const uint32_t kDpad       = PAD_BTN_UP | PAD_BTN_DOWN | PAD_BTN_LEFT | PAD_BTN_RIGHT;
static const uint64_t kRepeatWait = 350000;  // us before repeat starts
static const uint64_t kRepeatRate = 70000;   // us between repeats
static uint32_t g_repBtn  = 0;
static uint64_t g_repNext = 0;

// OPEN COMBO: D-pad Down + Cross held together.
static const uint32_t kOpenCombo = PAD_BTN_DOWN | PAD_BTN_CROSS;

// ScePadData: 0: u32 buttons, 4: leftStick x,y, 6: rightStick x,y, 8: L2,R2
void Pad_Filter(void* padData)
{
    uint8_t* d = (uint8_t*)padData;

    uint32_t buttons;
    memcpy(&buttons, d, 4);

    uint32_t pressed = buttons & ~g_prev;
    g_prev = buttons;

    const bool wasOpen = Menu_IsOpen();

    if (!wasOpen) {
        if ((buttons & kOpenCombo) == kOpenCombo && (pressed & kOpenCombo)) {
            Menu_Toggle();
            g_repBtn = 0;
        }
    } else {
        uint64_t now = (uint64_t)sceKernelGetProcessTime();
        uint32_t nav = pressed;

        uint32_t newDpad = pressed & kDpad;
        if (newDpad) {
            g_repBtn  = newDpad & (~newDpad + 1);
            g_repNext = now + kRepeatWait;
        } else if (g_repBtn && (buttons & g_repBtn)) {
            if (now >= g_repNext) {
                nav |= g_repBtn;
                g_repNext = now + kRepeatRate;
            }
        } else {
            g_repBtn = 0;
        }

        Menu_Input(nav);
    }

    const bool isOpen = Menu_IsOpen();

    if (wasOpen || isOpen)
        g_swallow = true;

    if (!isOpen && buttons == 0)
        g_swallow = false;

    if (g_swallow) {
        uint32_t zero = 0;
        memcpy(d, &zero, 4);
        d[4] = d[5] = d[6] = d[7] = 0x80;
        d[8] = d[9] = 0;
    }
}

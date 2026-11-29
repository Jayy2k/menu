#include "pad.h"
#include "menu.h"
#include <string.h>

static uint32_t g_prev = 0;

// ScePadData layout (start of struct):
//   0: u32 buttons
//   4: leftStick  x,y
//   6: rightStick x,y
//   8: analog L2, R2
void Pad_Filter(void* padData)
{
    uint8_t* d = (uint8_t*)padData;

    uint32_t buttons;
    memcpy(&buttons, d, 4);

    uint32_t pressed = buttons & ~g_prev;
    g_prev = buttons;

    const bool wasOpen = Menu_IsOpen();
    const uint32_t combo = PAD_BTN_L3 | PAD_BTN_R3;

    if ((buttons & combo) == combo && (pressed & combo))
        Menu_Toggle();
    else if (wasOpen)
        Menu_Input(pressed);

    // Hide input from the game while the menu is (or just was) open.
    if (wasOpen || Menu_IsOpen()) {
        uint32_t zero = 0;
        memcpy(d, &zero, 4);
        d[4] = d[5] = d[6] = d[7] = 0x80;   // sticks centered
        d[8] = d[9] = 0;                    // triggers released
    }
}
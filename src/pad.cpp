#include "pad.h"
#include <orbis/ScePad.h>
#include <orbis/libkernel.h>
#include "menu.h"

static ScePthread g_thread;
static volatile bool g_run = false;
static int g_pad = -1;

int Pad_Open()
{
    scePadInit();
    ScePadOpenParam param = {0};
    for (uint32_t user = 0; user < 4; user++) {
        int h = scePadOpen(user, SCE_PAD_PORT_TYPE_STANDARD, 0, &param);
        if (h >= 0) return h;
    }
    int h = scePadOpen(0xFFFFFFFF, SCE_PAD_PORT_TYPE_STANDARD, 0, &param);
    return h;
}

void Pad_Close(int handle) { if (handle >= 0) scePadClose(handle); }

static void* padThread(void*)
{
    ScePadData data;
    uint32_t prev = 0;
    while (g_run) {
        if (g_pad < 0) g_pad = Pad_Open();
        if (g_pad >= 0 && scePadReadState(g_pad, &data) == 0 && data.connected) {
            uint32_t pressed = data.buttons & ~prev;
            prev = data.buttons;

            const uint32_t combo = SCE_PAD_BUTTON_L3 | SCE_PAD_BUTTON_R3;
            if ((data.buttons & combo) == combo && (pressed & combo))
                Menu_Toggle();
            else if (Menu_IsOpen())
                Menu_Input(pressed);
        } else {
            prev = 0;
            sceKernelUsleep(250000);
        }
        sceKernelUsleep(16000); // ~60 Hz
    }
    Pad_Close(g_pad);
    g_pad = -1;
    return nullptr;
}

void Pad_Start()
{
    g_run = true;
    scePthreadCreate(&g_thread, nullptr, padThread, nullptr, "menu-pad");
}

void Pad_Stop()
{
    g_run = false;
    scePthreadJoin(g_thread, nullptr);
}
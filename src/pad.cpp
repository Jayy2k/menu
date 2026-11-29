#include "pad.h"
#include <string.h>
#include <orbis/ScePad.h>
#include <orbis/libkernel.h>
#include "menu.h"

static ScePthread g_thread;
static bool g_threadOk = false;
static volatile bool g_run = false;
static int g_pad = -1;

int Pad_Open()
{
    scePadInit();
    ScePadOpenParam param;
    memset(&param, 0, sizeof(param));
    for (uint32_t user = 0; user < 4; user++) {
        int h = scePadOpen(user, SCE_PAD_PORT_TYPE_STANDARD, 0, &param);
        if (h >= 0) return h;
    }
    return scePadOpen(0xFFFFFFFF, SCE_PAD_PORT_TYPE_STANDARD, 0, &param);
}

void Pad_Close(int handle) { if (handle >= 0) scePadClose(handle); }

static void* padThread(void*)
{
    ScePadData data;
    memset(&data, 0, sizeof(data));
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
    if (g_threadOk) return;
    g_run = true;
    if (scePthreadCreate(&g_thread, nullptr, padThread, nullptr, "menu-pad") == 0)
        g_threadOk = true;
    else
        g_run = false;
}

void Pad_Stop()
{
    g_run = false;
    if (g_threadOk) {
        scePthreadJoin(g_thread, nullptr);
        g_threadOk = false;
    }
}
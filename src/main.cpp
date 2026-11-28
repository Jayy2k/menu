#include <stdint.h>
#include <string.h>
#include <orbis/libkernel.h>
#include <orbis/ScePad.h>
#include <orbis/SceVideoOut.h>

#include "hook.h"
#include "pad.h"
#include "render.h"
#include "menu.h"

static int (*oSubmitFlip)(int, int, int64_t) = nullptr;
static bool g_started = false;
static float g_fps = 0.0f;
static uint64_t g_last = 0;

static int hkSubmitFlip(int handle, int index, int64_t flipArg)
{
    if (g_started && Render_Init()) {
        uint64_t now = sceKernelGetProcessTimeLow();
        if (g_last) {
            float dt = (float)(now - g_last) / 1000000.0f;
            if (dt > 0.0f) g_fps = g_fps * 0.9f + (1.0f / dt) * 0.1f;
        }
        g_last = now;

        Render_Begin(handle);
        if (Mods::debug)
            Render_Text(20, 20, "FPS", 0xFF54D65Fu, 2);
        if (g_fps > 0.0f) {
            char buf[16];
            int f = (int)g_fps;
            int n = 0;
            if (f >= 100) buf[n++] = '0' + (f / 100) % 10;
            if (f >= 10)  buf[n++] = '0' + (f / 10) % 10;
            buf[n++] = '0' + f % 10;
            buf[n] = 0;
            Render_Text(56, 20, buf, 0xFF54D65Fu, 2);
        }
        if (Menu_IsOpen()) Menu_Draw();
        Render_End();
    }
    return oSubmitFlip(handle, index, flipArg);
}

static uint64_t Resolve(int mod, const char* name)
{
    uint64_t addr = 0;
    if (sceKernelDlsym(mod, name, (void**)&addr) != 0) return 0;
    return addr;
}

extern "C" __attribute__((visibility("default"))) int module_start(size_t argc, const void* argv)
{
    int voMod = sceKernelLoadStartModule("libSceVideoOut.sprx", 0, nullptr, 0, nullptr, nullptr);
    int padMod = sceKernelLoadStartModule("libScePad.sprx", 0, nullptr, 0, nullptr, nullptr);
    if (voMod < 0 || padMod < 0) return 1;

    uint64_t target = Resolve(voMod, "sceVideoOutSubmitFlip");
    if (!target) return 1;
    if (!Hook_Install((void*)target, (void*)hkSubmitFlip, (void**)&oSubmitFlip)) return 1;

    Pad_Start();
    g_started = true;
    return 0;
}

extern "C" __attribute__((visibility("default"))) int module_stop(size_t argc, const void* argv)
{
    g_started = false;
    Pad_Stop();
    Menu_Reset();
    Render_Shutdown();
    return 0;
}
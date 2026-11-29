#include <stdint.h>
#include <string.h>
#include <orbis/libkernel.h>
#include <orbis/ScePad.h>
#include <orbis/SceVideoOut.h>

#include "hook.h"
#include "pad.h"
#include "render.h"
#include "menu.h"

static int (*oSubmitFlip)(int, int, uint32_t, int64_t) = nullptr;
static int (*oRegisterBuffers)(int, int, void* const*, int, const void*) = nullptr;

static void* g_flipTarget = nullptr;
static void* g_regTarget  = nullptr;

static volatile bool g_started = false;
static float    g_fps  = 0.0f;
static uint32_t g_last = 0;

static int hkRegisterBuffers(int handle, int startIndex, void* const* addresses,
                             int num, const void* attr)
{
    int r = oRegisterBuffers(handle, startIndex, addresses, num, attr);
    if (r >= 0 && g_started && addresses && attr) {
        // SceVideoOutBufferAttribute starts with six 32-bit fields:
        // format, tilingMode, aspectRatio, width, height, pitchInPixel
        uint32_t a[6];
        memcpy(a, attr, sizeof(a));
        Render_RegisterBuffers(startIndex, num, addresses, a[3], a[4], a[5]);
    }
    return r;
}

static int hkSubmitFlip(int handle, int index, uint32_t flipMode, int64_t flipArg)
{
    if (g_started && Render_Init()) {
        uint32_t now = sceKernelGetProcessTimeLow();
        if (g_last) {
            uint32_t dtUs = now - g_last;          // unsigned math survives wraparound
            if (dtUs) g_fps = g_fps * 0.9f + (1000000.0f / (float)dtUs) * 0.1f;
        }
        g_last = now;

        if (Render_Begin(handle, index)) {
            if (Mods::debug && g_fps > 0.0f) {
                char buf[16];
                int n = 0;
                buf[n++] = 'F'; buf[n++] = 'P'; buf[n++] = 'S'; buf[n++] = ' ';
                int f = (int)g_fps;
                if (f > 999) f = 999;
                if (f >= 100) buf[n++] = '0' + (f / 100) % 10;
                if (f >= 10)  buf[n++] = '0' + (f / 10) % 10;
                buf[n++] = '0' + f % 10;
                buf[n] = 0;
                Render_Text(20, 20, buf, 0xFF54D65Fu, 2);
            }
            if (Menu_IsOpen()) Menu_Draw();
            Render_End();
        }
    }
    return oSubmitFlip(handle, index, flipMode, flipArg);
}

static uint64_t Resolve(int mod, const char* name)
{
    uint64_t addr = 0;
    if (sceKernelDlsym(mod, name, (void**)&addr) != 0) return 0;
    return addr;
}

extern "C" __attribute__((visibility("default"))) int module_start(size_t argc, const void* argv)
{
    int voMod  = sceKernelLoadStartModule("libSceVideoOut.sprx", 0, nullptr, 0, nullptr, nullptr);
    int padMod = sceKernelLoadStartModule("libScePad.sprx", 0, nullptr, 0, nullptr, nullptr);
    if (voMod < 0 || padMod < 0) return 1;

    uint64_t flip = Resolve(voMod, "sceVideoOutSubmitFlip");
    if (!flip) return 1;
    uint64_t reg = Resolve(voMod, "sceVideoOutRegisterBuffers");

    g_started = true;

    if (reg && Hook_Install((void*)reg, (void*)hkRegisterBuffers, (void**)&oRegisterBuffers))
        g_regTarget = (void*)reg;

    if (!Hook_Install((void*)flip, (void*)hkSubmitFlip, (void**)&oSubmitFlip)) {
        g_started = false;
        Hook_Remove(g_regTarget);
        g_regTarget = nullptr;
        return 1;
    }
    g_flipTarget = (void*)flip;

    Pad_Start();
    return 0;
}

extern "C" __attribute__((visibility("default"))) int module_stop(size_t argc, const void* argv)
{
    g_started = false;
    Hook_Remove(g_flipTarget);
    Hook_Remove(g_regTarget);
    g_flipTarget = g_regTarget = nullptr;
    sceKernelUsleep(200000);        // let in-flight hook calls finish
    Pad_Stop();
    Menu_Reset();
    Render_Shutdown();
    return 0;
}
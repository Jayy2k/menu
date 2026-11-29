#include <stdint.h>
#include <stddef.h>
#include <string.h>

#include <orbis/libkernel.h>

#include "hook.h"
#include "pad.h"
#include "render.h"
#include "menu.h"

// Accessors added to render.cpp (safe to re-declare if render.h already has them).
uint32_t Render_Width();
uint32_t Render_Height();

static int (*oSubmitFlip)(int, int, uint32_t, int64_t) = nullptr;
static int (*oRegisterBuffers)(int, int, void* const*, int, const void*) = nullptr;
static int (*oPadReadState)(int, void*) = nullptr;
static int (*oPadRead)(int, void*, int) = nullptr;

static volatile bool g_started = false;
static volatile int  g_initState = 0;
static float    g_fps = 0.0f;
static uint64_t g_last = 0;

static uint64_t NowUs()
{
    return (uint64_t)sceKernelGetProcessTime();
}

// No libc: static request with initial values, hand-written copy loop.
static volatile int g_notifyLock = 0;
static OrbisNotificationRequest g_req{
    OrbisNotificationRequestType::NotificationRequest,
    0, 0, 0, -1, 0, 0, 0, 0, 0, 0, 0,
    "", "", ""
};

static void Notify(const char* msg)
{
    if (__sync_lock_test_and_set(&g_notifyLock, 1))
        return;

    size_t cap = sizeof(g_req.message) - 1;
    size_t i = 0;
    for (; msg[i] && i < cap; i++)
        g_req.message[i] = msg[i];
    g_req.message[i] = '\0';

    sceKernelSendNotificationRequest(0, &g_req, sizeof(g_req), 0);
    __sync_lock_release(&g_notifyLock);
}

static int hkPadReadState(int handle, void* data)
{
    if (!oPadReadState)
        return 0;

    int r = oPadReadState(handle, data);

    if (g_started && r == 0 && data)
        Pad_Filter(data);

    return r;
}

static int hkPadRead(int handle, void* data, int num)
{
    if (!oPadRead)
        return 0;

    int r = oPadRead(handle, data, num);

    if (g_started && r > 0 && data)
        Pad_Filter(data);

    return r;
}

static int hkRegisterBuffers(
    int handle,
    int startIndex,
    void* const* addresses,
    int num,
    const void* attr)
{
    if (!oRegisterBuffers)
        return 0;

    int r = oRegisterBuffers(handle, startIndex, addresses, num, attr);

    if (r >= 0 && g_started && addresses && attr) {
        // format, tilingMode, aspectRatio, width, height, pitchInPixel
        uint32_t a[6];
        memcpy(a, attr, sizeof(a));

        Render_RegisterBuffers(
            startIndex, num, addresses,
            a[3], a[4], a[5], a[0], a[1]);
    }

    return r;
}

static int hkSubmitFlip(
    int handle,
    int index,
    uint32_t flipMode,
    int64_t flipArg)
{
    if (!oSubmitFlip)
        return 0;

    if (g_started) {
        uint64_t now = NowUs();

        if (g_last != 0 && now > g_last) {
            uint64_t dt = now - g_last;
            g_fps = g_fps * 0.9f + (1000000.0f / (float)dt) * 0.1f;
        }
        g_last = now;

        if (Render_Begin(handle, index)) {
            if (Mods::debug && g_fps > 0.0f) {
                char buf[16];
                int n = 0;

                buf[n++] = 'F';
                buf[n++] = 'P';
                buf[n++] = 'S';
                buf[n++] = ' ';

                int f = (int)g_fps;
                if (f > 999) f = 999;

                if (f >= 100) buf[n++] = '0' + (f / 100) % 10;
                if (f >= 10)  buf[n++] = '0' + (f / 10) % 10;
                buf[n++] = '0' + f % 10;
                buf[n] = '\0';

                Render_Text(20, 20, buf, 0xFF54D65Fu, 2);
            }

            if (Mods::crosshair) {
                float cx = Render_Width()  * 0.5f;
                float cy = Render_Height() * 0.5f;
                Render_Rect(cx - 8, cy - 1, 16, 2, 0xFF54D65Fu);
                Render_Rect(cx - 1, cy - 8, 2, 16, 0xFF54D65Fu);
            }

            if (Menu_IsOpen())
                Menu_Draw();

            Render_End();
        }
    }

    return oSubmitFlip(handle, index, flipMode, flipArg);
}

static uint64_t Resolve(int mod, const char* name)
{
    uint64_t addr = 0;

    if (sceKernelDlsym(mod, name, (void**)&addr) != 0)
        return 0;

    return addr;
}

static bool Install(int mod, const char* name, void* detour, void** orig)
{
    uint64_t addr = Resolve(mod, name);

    if (addr == 0)
        return false;

    return Hook_Install((void*)addr, detour, orig);
}

static int Initialize()
{
    int voMod = sceKernelLoadStartModule(
        "libSceVideoOut.sprx", 0, nullptr, 0, nullptr, nullptr);

    int padMod = sceKernelLoadStartModule(
        "libScePad.sprx", 0, nullptr, 0, nullptr, nullptr);

    if (voMod < 0 || padMod < 0) {
        Notify("menu: module load failed");
        return 1;
    }

    bool flip = Install(voMod, "sceVideoOutSubmitFlip",
                        (void*)hkSubmitFlip, (void**)&oSubmitFlip);

    bool reg = Install(voMod, "sceVideoOutRegisterBuffers",
                       (void*)hkRegisterBuffers, (void**)&oRegisterBuffers);

    bool padState = Install(padMod, "scePadReadState",
                            (void*)hkPadReadState, (void**)&oPadReadState);

    bool padRead = Install(padMod, "scePadRead",
                           (void*)hkPadRead, (void**)&oPadRead);

    if (!flip || !reg || !(padState || padRead)) {
        // Hooks that did install stay as pass-through because g_started is false.
        Notify("menu: hook install failed");
        return 1;
    }

    g_started = true;
    Notify("menu: hooked OK, L3+R3 to open");
    return 0;
}

static void* InitThread(void*)
{
    Initialize();
    return nullptr;
}

static int Shutdown()
{
    g_started = false;   // detours become pass-through
    Menu_Reset();
    return 0;
}

extern "C" int MenuStart(size_t, const void*, void*)
{
    if (__sync_val_compare_and_swap(&g_initState, 0, 1) != 0)
        return 0;

    OrbisPthread th;
    if (scePthreadCreate(&th, nullptr, InitThread, nullptr, "menu-init") != 0)
        g_initState = 0;

    return 0;
}

extern "C" int MenuStop(size_t, const void*, void*)
{
    return Shutdown();
}

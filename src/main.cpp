#include <stdint.h>
#include <stddef.h>
#include <string.h>

#include <orbis/libkernel.h>

#include "hook.h"
#include "pad.h"
#include "render.h"
#include "menu.h"

#ifndef MENU_VERSION_STR
#define MENU_VERSION_STR "v0.01"
#endif

// Change this to wherever your release bundle drops the icon relative to
// the plugin folder. GoldHEN plugin PRXs run with cwd unset, so use an
// absolute path on the console, not a relative one.
#define MENU_ICON_PATH "/data/proxy/icon.png"

enum {
    T_FLIP,
    T_REG,
    T_PADSTATE,
    T_PADREAD,
    T_COUNT
};

static int (*oSubmitFlip)(
    int,
    int,
    uint32_t,
    int64_t
) = nullptr;

static int (*oRegisterBuffers)(
    int,
    int,
    void* const*,
    int,
    const void*
) = nullptr;

static int (*oPadReadState)(
    int,
    void*
) = nullptr;

static int (*oPadRead)(
    int,
    void*,
    int
) = nullptr;

static void* g_targets[T_COUNT] = {
    nullptr,
    nullptr,
    nullptr,
    nullptr
};

static volatile bool g_started = false;
static volatile bool g_padNotified = false;
static float g_fps = 0.0f;
static uint64_t g_last = 0;

static uint64_t NowUs()
{
    return (uint64_t)sceKernelGetProcessTime();
}

static void Notify(const char* msg)
{
    OrbisNotificationRequest req{
        OrbisNotificationRequestType::NotificationRequest,
        0, 0, 0, 0, -1, 0, 0, 0, 0, 0, 0,
        "", "", ""
    };
    strncpy(req.message, msg, sizeof(req.message) - 1);
    sceKernelSendNotificationRequest(0, &req, sizeof(req), 0);
}

// Same as Notify() but swaps the system default icon for iconPath.
// If iconPath doesn't resolve on the console the notification still
// fires, it just falls back to the default icon silently.
static void NotifyIcon(const char* msg, const char* iconPath)
{
    OrbisNotificationRequest req{
        OrbisNotificationRequestType::NotificationRequest,
        0, 0, 0, 1, -1, 0, 0, 0, 0, 0, 0,
        "", "", ""
    };
    strncpy(req.message, msg, sizeof(req.message) - 1);
    strncpy(req.iconUri, iconPath, sizeof(req.iconUri) - 1);
    sceKernelSendNotificationRequest(0, &req, sizeof(req), 0);
}

static int hkPadReadState(int handle, void* data)
{
    int r = oPadReadState(handle, data);

    if (g_started && r == 0 && data) {
        if (!g_padNotified) {
            g_padNotified = true;
            Notify("proxy-" MENU_VERSION_STR ": pad hook firing");
        }
        Pad_Filter(data);
    }

    return r;
}

static int hkPadRead(int handle, void* data, int num)
{
    int r = oPadRead(handle, data, num);

    if (g_started && r > 0 && data) {
        if (!g_padNotified) {
            g_padNotified = true;
            Notify("proxy-" MENU_VERSION_STR ": pad hook firing");
        }
        Pad_Filter(data);
    }

    return r;
}

static int hkRegisterBuffers(
    int handle,
    int startIndex,
    void* const* addresses,
    int num,
    const void* attr
)
{
    int r = oRegisterBuffers(
        handle,
        startIndex,
        addresses,
        num,
        attr
    );

    if (r >= 0 && g_started && addresses && attr) {
        // SceVideoOutBufferAttribute begins with six 32-bit fields:
        // format, tilingMode, aspectRatio, width, height, pitchInPixel
        uint32_t a[6];
        memcpy(a, attr, sizeof(a));

        Render_RegisterBuffers(
            startIndex,
            num,
            addresses,
            a[3],
            a[4],
            a[5],
            a[0],
            a[1]
        );
    }

    return r;
}

static int hkSubmitFlip(
    int handle,
    int index,
    uint32_t flipMode,
    int64_t flipArg
)
{
    if (g_started) {
        uint64_t now = NowUs();

        if (g_last != 0 && now > g_last) {
            uint64_t dt = now - g_last;

            g_fps =
                g_fps * 0.9f +
                (1000000.0f / (float)dt) * 0.1f;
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

                if (f > 999)
                    f = 999;

                if (f >= 100)
                    buf[n++] = '0' + (f / 100) % 10;

                if (f >= 10)
                    buf[n++] = '0' + (f / 10) % 10;

                buf[n++] = '0' + f % 10;
                buf[n] = '\0';

                Render_Text(
                    20,
                    20,
                    buf,
                    0xFF54D65Fu,
                    2
                );
            }

            if (Menu_IsOpen())
                Menu_Draw();

            Render_End();
        }
    }

    return oSubmitFlip(
        handle,
        index,
        flipMode,
        flipArg
    );
}

static uint64_t Resolve(
    int mod,
    const char* name
)
{
    uint64_t addr = 0;

    if (sceKernelDlsym(mod, name, (void**)&addr) != 0)
        return 0;

    return addr;
}

static bool Install(
    int mod,
    const char* name,
    void* detour,
    void** orig,
    int slot
)
{
    uint64_t addr = Resolve(mod, name);

    if (addr == 0)
        return false;

    if (!Hook_Install((void*)addr, detour, orig))
        return false;

    g_targets[slot] = (void*)addr;
    return true;
}

static void RemoveAll()
{
    for (int i = 0; i < T_COUNT; i++) {
        if (g_targets[i] != nullptr)
            Hook_Remove(g_targets[i]);

        g_targets[i] = nullptr;
    }
}

static int Initialize()
{
    int voMod = sceKernelLoadStartModule(
        "libSceVideoOut.sprx",
        0,
        nullptr,
        0,
        nullptr,
        nullptr
    );

    int padMod = sceKernelLoadStartModule(
        "libScePad.sprx",
        0,
        nullptr,
        0,
        nullptr,
        nullptr
    );

    if (voMod < 0 || padMod < 0) {
        Notify("proxy-" MENU_VERSION_STR ": module load failed");
        return 1;
    }

    g_started = true;

    bool flip = Install(
        voMod,
        "sceVideoOutSubmitFlip",
        (void*)hkSubmitFlip,
        (void**)&oSubmitFlip,
        T_FLIP
    );

    bool registerBuffers = Install(
        voMod,
        "sceVideoOutRegisterBuffers",
        (void*)hkRegisterBuffers,
        (void**)&oRegisterBuffers,
        T_REG
    );

    bool padState = Install(
        padMod,
        "scePadReadState",
        (void*)hkPadReadState,
        (void**)&oPadReadState,
        T_PADSTATE
    );

    bool padRead = Install(
        padMod,
        "scePadRead",
        (void*)hkPadRead,
        (void**)&oPadRead,
        T_PADREAD
    );

    if (!flip ||
        !registerBuffers ||
        !(padState || padRead)) {
        Notify("proxy-" MENU_VERSION_STR ": hook install failed");
        g_started = false;
        RemoveAll();
        return 1;
    }

    NotifyIcon("proxy-" MENU_VERSION_STR "-loaded", MENU_ICON_PATH);
    return 0;
}

static int Shutdown()
{
    g_started = false;
    RemoveAll();

    // Let active hook calls finish before tearing down resources.
    sceKernelUsleep(200000);

    Menu_Reset();
    Render_Shutdown();

    return 0;
}

extern "C" int MenuStart(size_t, const void*, void*)
{
    return Initialize();
}

extern "C" int MenuStop(size_t, const void*, void*)
{
    return Shutdown();
}
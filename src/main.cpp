#include <stdint.h>
#include <stddef.h>
#include <string.h>

#include <orbis/libkernel.h>

#include "hook.h"
#include "pad.h"
#include "render.h"
#include "menu.h"
#include "mods.h"

// Diagnostics defined in hook.cpp.
extern int     g_hookErr;
extern uint8_t g_hookBytes[8];

static char* PutStr(char* p, const char* s);

static int (*oSubmitFlip)(int, int, uint32_t, int64_t) = nullptr;
static int (*oRegisterBuffers)(int, int, void* const*, int, const void*) = nullptr;

static int (*oPadReadState)(int, void*, uint64_t, uint64_t) = nullptr;
static int (*oPadRead)(int, void*, uint64_t, uint64_t) = nullptr;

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

static int hkPadReadState(int handle, void* data, uint64_t a3, uint64_t a4)
{
    if (!oPadReadState)
        return 0;

    int r = oPadReadState(handle, data, a3, a4);

    if (g_started && r == 0 && data)
        Pad_Filter(data);

    return r;
}

static int hkPadRead(int handle, void* data, uint64_t a3, uint64_t a4)
{
    if (!oPadRead)
        return 0;

    int r = oPadRead(handle, data, a3, a4);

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

        // One-time report of the buffer format/tiling. Linear (tile 0x1) is
        // required for the menu to draw.
        static volatile bool reported = false;
        if (!reported) {
            reported = true;
            char b[80];
            char* p = PutStr(b, "menu: fmt 0x");
            const char* hx = "0123456789ABCDEF";
            for (int s = 28; s >= 0; s -= 4) *p++ = hx[(a[0] >> s) & 15];
            p = PutStr(p, " tile 0x");
            for (int s = 28; s >= 0; s -= 4) *p++ = hx[(a[1] >> s) & 15];
            *p = '\0';
            Notify(b);
        }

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
        Mods_Tick();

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

// If a function is "xor reg,reg ; jmp rel32" or just "jmp rel32",
// return the jump destination. Otherwise return addr unchanged.
static uint64_t FollowStub(uint64_t addr)
{
    const uint8_t* p = (const uint8_t*)addr;
    int off = -1;

    if (p[0] == 0xE9) {
        off = 0;
    } else if (p[0] == 0x31 &&
               (p[1] & 0xC0) == 0xC0 &&
               ((p[1] >> 3) & 7) == (p[1] & 7) &&
               p[2] == 0xE9) {
        off = 2;
    }

    if (off < 0)
        return addr;

    int32_t rel;
    memcpy(&rel, p + off + 1, 4);
    return addr + off + 5 + (int64_t)rel;
}

static char* PutStr(char* p, const char* s)
{
    while (*s) *p++ = *s++;
    return p;
}

static char* PutInt(char* p, int v)
{
    if (v >= 100) *p++ = '0' + (v / 100) % 10;
    if (v >= 10)  *p++ = '0' + (v / 10) % 10;
    *p++ = '0' + v % 10;
    return p;
}

static void PutHex(char*& p, uint8_t v)
{
    const char* h = "0123456789ABCDEF";
    *p++ = h[v >> 4];
    *p++ = h[v & 15];
    *p++ = ' ';
}

// Returns 0 on success, otherwise an error code (100 = symbol not found).
static int Install(int mod, const char* name, void* detour, void** orig,
                   uint8_t* bytesOut, bool follow)
{
    uint64_t addr = Resolve(mod, name);

    if (addr == 0)
        return 100;

    if (follow)
        addr = FollowStub(addr);

    if (!Hook_Install((void*)addr, detour, orig)) {
        if (g_hookErr == 3)
            memcpy(bytesOut, g_hookBytes, 8);
        return g_hookErr ? g_hookErr : 99;
    }

    return 0;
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

    static const char* tags[4] = { "FLIP", "REG", "PADSTATE", "PADREAD" };
    int err[4];
    uint8_t bytes[4][8];
    memset(bytes, 0, sizeof(bytes));

    err[0] = Install(voMod, "sceVideoOutSubmitFlip",
                     (void*)hkSubmitFlip, (void**)&oSubmitFlip, bytes[0], false);
    err[1] = Install(voMod, "sceVideoOutRegisterBuffers",
                     (void*)hkRegisterBuffers, (void**)&oRegisterBuffers, bytes[1], false);
    err[2] = Install(padMod, "scePadReadState",
                     (void*)hkPadReadState, (void**)&oPadReadState, bytes[2], true);
    err[3] = Install(padMod, "scePadRead",
                     (void*)hkPadRead, (void**)&oPadRead, bytes[3], true);

    int failed = 0;
    for (int i = 0; i < 4; i++)
        if (err[i]) failed++;

    // The menu needs FLIP, REG, and at least one of the two pad hooks.
    bool critical = err[0] || err[1] || (err[2] && err[3]);

    char buf[256];
    char* p = buf;

    if (failed == 0) {
        p = PutStr(p, "menu: 4/4 hooks OK, DOWN+X to open");
    } else {
        p = PutStr(p, "menu: ");
        p = PutInt(p, failed);
        p = PutStr(p, failed == 1 ? " hook failed: " : " hooks failed: ");

        for (int i = 0; i < 4; i++) {
            if (!err[i]) continue;
            p = PutStr(p, tags[i]);
            p = PutStr(p, " E");
            p = PutInt(p, err[i]);
            *p++ = ' ';
            if (err[i] == 3)
                for (int b = 0; b < 8; b++)
                    PutHex(p, bytes[i][b]);
        }

        p = PutStr(p, critical ? "- menu OFF" : "- menu ON");
    }
    *p = '\0';
    Notify(buf);

    if (critical)
        return 1;

    g_started = true;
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
    Mods_Shutdown();     // switch every effect off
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

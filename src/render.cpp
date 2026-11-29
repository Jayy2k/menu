#include "render.h"
#include "font.h"
#include <string.h>
#include <orbis/SceGnm.h>
#include <orbis/SceVideoOut.h>
#include <orbis/libkernel.h>
#include "sysdefs.h"

#include "vs_sb.h"   // generated from shaders/vs.glsl
#include "ps_sb.h"   // generated from shaders/ps.glsl

struct Vertex { float x, y; uint32_t color; };
struct FrameBuf { void* addr; uint32_t w, h, pitch; };

#define CMD_DWORDS  (0x8000)
#define VTX_COUNT   (0x8000)
#define MAX_BUFFERS (16)

static void*     g_cmdMem = nullptr;
static Vertex*   g_vtxMem = nullptr;
static uint32_t* g_cmd = nullptr;
static uint32_t  g_vtxUsed = 0;
static uint32_t  g_w = 1920, g_h = 1080;
static uint64_t  g_vtxAddr = 0;
static bool      g_ready = false;
static FrameBuf  g_bufs[MAX_BUFFERS];

bool Render_Init()
{
    if (g_cmdMem && g_vtxMem) return true;

    if (!g_cmdMem) {
        void* p = nullptr;
        if (sceKernelMapNamedFlexibleMemory(&p, CMD_DWORDS * 4,
                PROT_READ | PROT_WRITE, MAP_ANONYMOUS | MAP_PRIVATE, "menu-cmd") != 0)
            return false;
        g_cmdMem = p;
    }
    if (!g_vtxMem) {
        void* p = nullptr;
        if (sceKernelMapNamedFlexibleMemory(&p, VTX_COUNT * sizeof(Vertex),
                PROT_READ | PROT_WRITE, MAP_ANONYMOUS | MAP_PRIVATE, "menu-vtx") != 0)
            return false;
        g_vtxMem = (Vertex*)p;
    }
    g_vtxAddr = (uint64_t)g_vtxMem;
    return true;
}

void Render_RegisterBuffers(int startIndex, int num, void* const* addrs,
                            uint32_t w, uint32_t h, uint32_t pitch)
{
    for (int i = 0; i < num; i++) {
        int idx = startIndex + i;
        if (idx < 0 || idx >= MAX_BUFFERS) continue;
        g_bufs[idx].addr  = addrs[i];
        g_bufs[idx].w     = w;
        g_bufs[idx].h     = h;
        g_bufs[idx].pitch = pitch;
    }
}

void Render_Shutdown()
{
    g_ready = false;
    if (g_cmdMem) sceKernelMunmap(g_cmdMem, CMD_DWORDS * 4);
    if (g_vtxMem) sceKernelMunmap(g_vtxMem, VTX_COUNT * sizeof(Vertex));
    g_cmdMem = nullptr;
    g_vtxMem = nullptr;
    g_vtxUsed = 0;
    memset(g_bufs, 0, sizeof(g_bufs));
}

static inline void Push(float x, float y, uint32_t c)
{
    if (g_vtxUsed >= VTX_COUNT) return;
    g_vtxMem[g_vtxUsed].x = (x / (float)g_w) * 2.0f - 1.0f;
    g_vtxMem[g_vtxUsed].y = 1.0f - (y / (float)g_h) * 2.0f;
    g_vtxMem[g_vtxUsed].color = c;
    g_vtxUsed++;
}

void Render_Rect(float x, float y, float w, float h, uint32_t c)
{
    Push(x, y, c); Push(x + w, y, c); Push(x, y + h, c);
    Push(x + w, y, c); Push(x + w, y + h, c); Push(x, y + h, c);
}

void Render_Text(float x, float y, const char* s, uint32_t c, float px)
{
    for (; *s; s++) {
        const uint8_t* g = Font_Glyph(*s);
        if (g) {
            for (int row = 0; row < 7; row++)
                for (int col = 0; col < 5; col++)
                    if (g[row] & (1 << (4 - col)))
                        Render_Rect(x + col * px, y + row * px, px, px, c);
        }
        x += 6 * px;
    }
}

float Render_TextWidth(const char* s, float px)
{
    return strlen(s) * 6 * px;
}

bool Render_Begin(int videoOutHandle, int bufferIndex)
{
    (void)videoOutHandle;
    g_ready = false;

    if (!g_cmdMem || !g_vtxMem) return false;
    if (bufferIndex < 0 || bufferIndex >= MAX_BUFFERS) return false;

    const FrameBuf& fb = g_bufs[bufferIndex];
    if (!fb.addr || !fb.w || !fb.h) return false;   // buffer never seen: draw nothing

    g_w = fb.w;
    g_h = fb.h;
    g_vtxUsed = 0;

    GnmRenderTarget rt;
    memset(&rt, 0, sizeof(rt));
    rt.baseAddress = fb.addr;
    rt.width = g_w; rt.height = g_h;
    rt.pitch = fb.pitch ? fb.pitch : g_w;
    rt.numSamples = 1;
    rt.format = GNM_FMT_R8G8B8A8_SRGB;
    rt.tileMode = GNM_TM_LINEAR;

    g_cmd = (uint32_t*)g_cmdMem;
    uint32_t* c = g_cmd;
    c = sceGnmDrawInitDefaultHardwareState(c, CMD_DWORDS * 4);
    c = sceGnmSetRenderTarget(c, 0, &rt);
    c = sceGnmSetViewport(c, 0, 0, (float)g_w, (float)g_h, 0.0f, 1.0f);
    c = sceGnmSetScissor(c, 0, 0, 0, g_w, g_h);
    c = sceGnmSetVsShader(c, (const void*)vs_sb, 0);
    c = sceGnmSetPsShader(c, (const void*)ps_sb);
    c = sceGnmSetPrimitiveType(c, GNM_PRIM_TRIANGLELIST);
    c = sceGnmSetVtxBuffer(c, (uint32_t)(g_vtxAddr >> 2));
    c = sceGnmSetVtxAttrib(c, 0, GNM_FORMAT_F32_2, 0, 0, GNM_VTX_FETCH_PER_VERTEX);
    c = sceGnmSetVtxAttrib(c, 1, GNM_FORMAT_U8_4, 8, 1, GNM_VTX_FETCH_PER_VERTEX);
    g_cmd = c;

    g_ready = true;
    return true;
}

void Render_End()
{
    if (!g_ready) return;
    g_ready = false;

    if (g_vtxUsed) {
        uint32_t* c = g_cmd;
        c = sceGnmDrawIndexAuto(c, g_vtxUsed, 0);
        g_cmd = c;
    }
    uint32_t size = (uint32_t)((uint8_t*)g_cmd - (uint8_t*)g_cmdMem);
    void* dcb = g_cmdMem;
    sceGnmSubmitCommandBuffers(1, &dcb, &size);
}
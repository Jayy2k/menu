#include "render.h"
#include "font.h"
#include <string.h>

#define MAX_BUFFERS (16)

#define FMT_A8R8G8B8 0x80000000u
#define FMT_A8B8G8R8 0x80002200u
#define TILING_LINEAR 1u

struct FrameBuf {
    uint32_t* base;
    uint32_t  w, h, pitch;   // pitch in pixels
    uint32_t  format;
    uint32_t  tiling;
};

static FrameBuf  g_bufs[MAX_BUFFERS];
static FrameBuf* g_cur = nullptr;

bool Render_Init() { return true; }

uint32_t Render_Width()  { return g_cur ? g_cur->w : 0; }
uint32_t Render_Height() { return g_cur ? g_cur->h : 0; }

void Render_RegisterBuffers(int startIndex, int num, void* const* addrs,
                            uint32_t w, uint32_t h, uint32_t pitch,
                            uint32_t format, uint32_t tiling)
{
    for (int i = 0; i < num; i++) {
        int idx = startIndex + i;
        if (idx < 0 || idx >= MAX_BUFFERS) continue;
        g_bufs[idx].base   = (uint32_t*)addrs[i];
        g_bufs[idx].w      = w;
        g_bufs[idx].h      = h;
        g_bufs[idx].pitch  = pitch ? pitch : w;
        g_bufs[idx].format = format;
        g_bufs[idx].tiling = tiling;
    }
}

void Render_Shutdown()
{
    g_cur = nullptr;
    memset(g_bufs, 0, sizeof(g_bufs));
}

bool Render_Begin(int videoOutHandle, int bufferIndex)
{
    (void)videoOutHandle;
    g_cur = nullptr;
    if (bufferIndex < 0 || bufferIndex >= MAX_BUFFERS) return false;

    FrameBuf* fb = &g_bufs[bufferIndex];
    if (!fb->base || !fb->w || !fb->h) return false;
    if (fb->tiling != TILING_LINEAR) return false;   // tiled buffers not supported yet
    if (fb->format != FMT_A8R8G8B8 && fb->format != FMT_A8B8G8R8) return false;

    g_cur = fb;
    return true;
}

void Render_End() { g_cur = nullptr; }

static inline uint32_t SwapRB(uint32_t c)
{
    return (c & 0xFF00FF00u) | ((c & 0xFFu) << 16) | ((c >> 16) & 0xFFu);
}

static inline uint32_t Blend(uint32_t dst, uint32_t src, uint32_t a)
{
    uint32_t ia = 255 - a;
    uint32_t r = ((src & 0xFF) * a + (dst & 0xFF) * ia) / 255;
    uint32_t g = (((src >> 8) & 0xFF) * a + ((dst >> 8) & 0xFF) * ia) / 255;
    uint32_t b = (((src >> 16) & 0xFF) * a + ((dst >> 16) & 0xFF) * ia) / 255;
    return 0xFF000000u | (b << 16) | (g << 8) | r;
}

void Render_Rect(float fx, float fy, float fw, float fh, uint32_t abgr)
{
    if (!g_cur) return;

    int x0 = (int)fx, y0 = (int)fy;
    int x1 = (int)(fx + fw + 0.5f), y1 = (int)(fy + fh + 0.5f);
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > (int)g_cur->w) x1 = (int)g_cur->w;
    if (y1 > (int)g_cur->h) y1 = (int)g_cur->h;
    if (x0 >= x1 || y0 >= y1) return;

    uint32_t a = abgr >> 24;
    if (!a) return;

    const bool swap = (g_cur->format != FMT_A8B8G8R8);

    for (int y = y0; y < y1; y++) {
        uint32_t* row = g_cur->base + (size_t)y * g_cur->pitch;
        for (int x = x0; x < x1; x++) {
            if (a == 255) {
                row[x] = swap ? SwapRB(abgr) : abgr;
            } else {
                uint32_t d = row[x];
                if (swap) d = SwapRB(d);
                uint32_t o = Blend(d, abgr, a);
                row[x] = swap ? SwapRB(o) : o;
            }
        }
    }
}

// Scanline rounded rect (no anti-aliasing).
void Render_RoundRect(float x, float y, float w, float h, float r, uint32_t abgr)
{
    if (!g_cur || w <= 0 || h <= 0) return;
    float maxR = (w < h ? w : h) * 0.5f;
    if (r > maxR) r = maxR;
    if (r < 1.0f) { Render_Rect(x, y, w, h, abgr); return; }

    int y0 = (int)y;
    int y1 = (int)(y + h + 0.5f);
    for (int row = y0; row < y1; row++) {
        float cy = (float)row + 0.5f;
        float d = 0.0f;
        if (cy < y + r)            d = (y + r) - cy;
        else if (cy > y + h - r)   d = cy - (y + h - r);

        float inset = 0.0f;
        if (d > 0.0f) {
            float t = r * r - d * d;
            if (t < 0.0f) t = 0.0f;
            inset = r - __builtin_sqrtf(t);
        }
        Render_Rect(x + inset, (float)row, w - 2.0f * inset, 1.0f, abgr);
    }
}

void Render_Text(float x, float y, const char* s, uint32_t c, float px)
{
    if (!s) return;

    for (; *s; s++) {
        const uint8_t* g = Font_Glyph((uint8_t)*s);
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

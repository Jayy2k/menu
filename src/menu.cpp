// src/menu.cpp
// NOT COMPILED.
//
// Nav model:
//   Root level = category selector. Cross at root enters the category.
//   Cross on a SUBMENU pushes a level. Circle pops. OPTIONS closes all.
//   Every level scrolls independently (EnsureVisible) with wrap-around.
//   Menu fades in/out over 150 ms (smoothstep-eased, whole-window alpha).
//   Selected row slides between positions (exponential approach).
#include "sysdefs.h"
#include "menu.h"
#include "menu_items.h"
#include "render.h"
#include "keyboard.h"
#include "mods.h"
#include "theme.h"

// --- colours -------------------------------------------------------------------
static float g_ma = 1.0f;   // global alpha multiplier (fade)
static inline uint32_t Fa(uint32_t c) {
    uint32_t a = (uint32_t)(((c >> 24) & 0xFFu) * g_ma);
    if (a > 255) a = 255;
    return (a << 24) | (c & 0x00FFFFFFu);
}
#define COL_BG      Fa(THEME_BG)
#define COL_SIDEBAR Fa(THEME_SIDEBAR)
#define COL_HEADER  Fa(THEME_HEADER)
#define COL_ACCENT  Fa(THEME_ACCENT)
#define COL_ROW     Fa(THEME_ROW)
#define COL_ROW_SEL Fa(THEME_ROW_SEL)
#define COL_TEXT    Fa(THEME_TEXT)
#define COL_DIM     Fa(THEME_DIM)
#define COL_TOAST   Fa(THEME_TOAST)

// --- geometry -------------------------------------------------------------------
struct Geo {
    float winW, winH, winX, winY, sideW, headH, rowH, gap, pad, scale;
};
static void Geo_Calc(Geo& g) {
    float sh = (float)Render_Height();
    if (sh < 240.0f) sh = 720.0f;
    float s = sh / 1080.0f;
    g.scale = s;
    g.winW  = THEME_WIN_W * s;
    g.winH  = THEME_WIN_H * s;
    g.winX  = (float)Render_Width() - g.winW - THEME_MARGIN * s;
    g.winY  = THEME_MARGIN * s;
    g.sideW = THEME_SIDE_W * s;
    g.headH = THEME_HEAD_H * s;
    g.rowH  = THEME_ROW_H * s;
    g.gap   = THEME_GAP * s;
    g.pad   = THEME_PAD * s;
}

// --- open state + fade ------------------------------------------------------------
static int32_t  g_open = 0;
static uint64_t g_fadeStartUs = 0;
static bool     g_fadeDir = false;      // false = out, true = in
static float    g_alpha = 0.0f;

#define MENU_FADE_US 150000ull

bool Menu_IsOpen() { return __atomic_load_n(&g_open, __ATOMIC_ACQUIRE) != 0; }

void Menu_Toggle() {
    int32_t o = g_open;
    __atomic_store_n(&g_open, o ? 0 : 1, __ATOMIC_RELEASE);
    g_fadeDir     = !o;
    g_fadeStartUs = sceKernelGetProcessTime();
    if (o) PadMarkClosedFrame();
}
void PadMarkClosedFrame();   // defined in pad.cpp

static void FadeTick() {
    uint64_t el = sceKernelGetProcessTime() - g_fadeStartUs;
    float t = (float)el / (float)MENU_FADE_US;
    if (t > 1.0f) t = 1.0f;

    g_alpha = g_fadeDir ? t : (1.0f - t);
    // smoothstep ease
    g_alpha = g_alpha * g_alpha * (3.0f - 2.0f * g_alpha);
}

// --- nav state (pad thread only) -----------------------------------------------------
#define MAX_DEPTH 8

struct Level {
    const Node* items;
    int         count;
    int         sel;
    int         scroll;
    const char* title;
};

static Level   g_stack[MAX_DEPTH];
static int     g_depth = 0;
static int     g_cat   = 0;
static uint64_t g_lastNavUs = 0;

// Root-level selection/scroll persist across submenu travel.
static int g_rootSel    = 0;
static int g_rootScroll = 0;

static const Node* RootItems() { return g_categories[g_cat].items; }
static int         RootCount() { return g_categories[g_cat].count; }
static const char* RootTitle() { return g_categories[g_cat].name; }

// --- toast ------------------------------------------------------------------------------
static char     g_toast[48];
static uint64_t g_toastUntil = 0;

void Menu_Toast(const char* msg) {
    size_t i = 0;
    if (msg) while (msg[i] && i < sizeof(g_toast) - 1) { g_toast[i] = msg[i]; ++i; }
    g_toast[i] = 0;
    g_toastUntil = sceKernelGetProcessTime() + 2000000ull;
}

// --- reset ---------------------------------------------------------------------------------
void Menu_Reset() {
    __atomic_store_n(&g_open, 0, __ATOMIC_RELEASE);
    g_depth = 0;
    g_cat   = 0;
    g_rootSel = 0;
    g_rootScroll = 0;
    g_toastUntil = 0;
    g_selInit = false;
}

// --- selection slide (flip thread) ------------------------------------------------------------
static float g_selY    = 0.0f;
static bool  g_selInit = false;

static void SelSnapReset() { g_selInit = false; }

// --- activation ---------------------------------------------------------------------------------
static void Activate(Node& n) {
    switch (n.type) {
    case NODE_TOGGLE: {
        if (n.flag) {
            bool v = !*n.flag;
            *n.flag = v;
            if (n.onToggle) n.onToggle(v);
            Menu_Toast(v ? "ENABLED - STUB" : "DISABLED - STUB");
        }
        break;
    }
    case NODE_ACTION:
        if (n.onAction) n.onAction();
        break;
    case NODE_SUBMENU:
        if (g_depth < MAX_DEPTH - 1 && n.count > 0 && n.children) {
            Level& L = g_stack[++g_depth];
            L.items  = n.children;
            L.count  = n.count;
            L.sel    = 0;
            L.scroll = 0;
            L.title  = n.label;
            SelSnapReset();     // level change = teleport, no slide across
        }
        break;
    case NODE_TEXT:
    default:
        break;
    }
}

static int& CurSelRef()    { return (g_depth == 0) ? g_rootSel    : g_stack[g_depth].sel; }
static int& CurScrollRef() { return (g_depth == 0) ? g_rootScroll : g_stack[g_depth].scroll; }

// --- input (pad thread) ---------------------------------------------------------------------------
void Menu_Input(uint32_t pressed) {
    if (Keyboard_IsOpen()) return;
    if (!Menu_IsOpen()) return;

    uint64_t now = sceKernelGetProcessTime();

    if (pressed & PRX_PAD_OPTIONS) { Menu_Toggle(); return; }

    if (pressed & PRX_PAD_CIRCLE) {
        if (g_depth > 0) { --g_depth; SelSnapReset(); }
        else Menu_Toggle();
        return;
    }

    if (pressed & PRX_PAD_CROSS) {
        const Node* items;
        int count;
        if (g_depth == 0) { items = RootItems(); count = RootCount(); }
        else { items = g_stack[g_depth].items; count = g_stack[g_depth].count; }

        if (count > 0 && items)
            Activate(const_cast<Node&>(items[CurSelRef()]));
        return;
    }

    bool nav = false;
    int  dir = 0;
    if (pressed & PRX_PAD_UP)   { dir = -1; nav = true; }
    if (pressed & PRX_PAD_DOWN) { dir = +1; nav = true; }

    if (nav) {
        if (now - g_lastNavUs < 40000) return;   // 25 Hz cap
        g_lastNavUs = now;

        int count = (g_depth == 0) ? RootCount() : g_stack[g_depth].count;
        if (count <= 0) return;

        int& sel = CurSelRef();
        sel += dir;
        if (sel < 0) sel = count - 1;            // wrap top -> bottom
        if (sel >= count) sel = 0;               // wrap bottom -> top
    }
}

// --- drawing ----------------------------------------------------------------------------------------
static inline int VisibleRows(const Geo& g) {
    int v = (int)((g.winH - g.headH - g.pad * 2.0f) / (g.rowH + g.gap));
    return v < 1 ? 1 : v;
}

// Clamp scroll so sel is visible and scroll never overshoots. Every level, every draw.
static void EnsureVisible(int count, int sel, int& scroll, int visible) {
    if (sel < scroll) scroll = sel;
    if (sel >= scroll + visible) scroll = sel - visible + 1;
    int maxScroll = count - visible;
    if (maxScroll < 0) maxScroll = 0;
    if (scroll > maxScroll) scroll = maxScroll;
    if (scroll < 0) scroll = 0;
}

static float AnimStep(float& v, float target, float rate) {
    if (v < target) { v += rate; if (v > target) v = target; }
    else            { v -= rate; if (v < target) v = target; }
    return v;
}

static void DrawRows(const Geo& g, const Node* items, int count,
                     int& sel, int& scroll) {
    float x = g.winX + g.sideW + g.pad;
    float w = g.winW - g.sideW - g.pad * 2.0f;
    float y = g.winY + g.headH + g.pad;

    int visible = VisibleRows(g);
    EnsureVisible(count, sel, scroll, visible);

    float fs = THEME_FONT_ROW * g.scale;
    if (fs < 8.0f) fs = 8.0f;

    // locate the selected row's target Y for the slide animation
    float selTargetY = y;
    for (int i = 0; i < visible; ++i) {
        int idx = scroll + i;
        if (idx >= count) break;
        if (idx == sel) { selTargetY = y + i * (g.rowH + g.gap); break; }
    }
    if (!g_selInit) { g_selY = selTargetY; g_selInit = true; }
    float step = (selTargetY - g_selY) * 0.35f;          // exponential approach
    if (step >  g.rowH) step =  g.rowH;                  // clamp teleports/wrap
    if (step < -g.rowH) step = -g.rowH;
    g_selY += step;

    for (int i = 0; i < visible; ++i) {
        int idx = scroll + i;
        if (idx >= count) break;

        const Node& n = items[idx];
        bool selRow = (idx == sel);

        float ry = y + i * (g.rowH + g.gap);

        if (selRow) {
            // sliding highlight bar (feature 3)
            Render_RoundRect(x, g_selY, w, g.rowH, THEME_RADIUS_ROW * g.scale,
                             COL_ROW_SEL);
            Render_Rect(x, g_selY + 6.0f * g.scale, 3.0f * g.scale,
                        g.rowH - 12.0f * g.scale, COL_ACCENT);
        } else if (n.type != NODE_TEXT) {
            Render_RoundRect(x, ry, w, g.rowH, THEME_RADIUS_ROW * g.scale,
                             COL_ROW);
        }

        float ty = ry + (g.rowH - fs * 7.0f) * 0.5f;
        Render_Text(x + g.pad, ty, n.label,
                    selRow ? COL_TEXT : COL_DIM, fs);

        float wx = x + w - g.pad - 40.0f * g.scale;
        if (n.type == NODE_TOGGLE) {
            bool on = n.flag && *n.flag;
            AnimStep(const_cast<float&>(n.anim), on ? 1.0f : 0.0f, 0.15f);
            float tw = 40.0f * g.scale, th = 18.0f * g.scale;
            float tx = x + w - g.pad - tw;
            float tyy = ry + (g.rowH - th) * 0.5f;
            Render_RoundRect(tx, tyy, tw, th, THEME_RADIUS_CTRL * g.scale,
                             on ? COL_ACCENT : COL_DIM);
            float kx = tx + 3.0f * g.scale +
                       n.anim * (tw - 6.0f * g.scale - th);
            Render_RoundRect(kx, tyy + 2.0f * g.scale, th - 4.0f * g.scale,
                             th - 4.0f * g.scale,
                             (th - 4.0f * g.scale) * 0.5f, COL_TEXT);
        } else if (n.type == NODE_SUBMENU) {
            Render_Text(wx, ty, ">", COL_ACCENT, fs);
        }
    }

    // scrollbar whenever the list overflows - any level (feature 6)
    if (count > visible) {
        float sbX = x + w + 4.0f * g.scale;
        float sbH = g.winH - g.headH - g.pad * 2.0f;
        float thumb = sbH * (float)visible / (float)count;
        float tpos  = sbH * (float)scroll / (float)count;
        Render_Rect(sbX, g.winY + g.headH + g.pad + tpos,
                    3.0f * g.scale, thumb, COL_ACCENT);
    }
}

// Breadcrumb: CAT > LEVEL2 > LEVEL3 (feature 5)
static void DrawHeader(const Geo& g) {
    float fs = THEME_FONT_HEADER * g.scale;
    if (fs < 8.0f) fs = 8.0f;
    float x = g.winX + g.sideW + g.pad;
    float y = g.winY + (g.headH - fs * 7.0f) * 0.5f;

    Render_Text(x, y, RootTitle(), COL_ACCENT, fs);
    float bx = x + Render_TextWidth(RootTitle(), fs) + 10.0f * g.scale;
    for (int d = 1; d <= g_depth; ++d) {
        Render_Text(bx, y, ">", COL_DIM, fs);
        bx += Render_TextWidth(">", fs) + 6.0f * g.scale;
        const char* t = g_stack[d].title ? g_stack[d].title : "?";
        Render_Text(bx, y, t, COL_ACCENT, fs);
        bx += Render_TextWidth(t, fs) + 10.0f * g.scale;
    }
}

static void DrawSidebar(const Geo& g) {
    Render_RoundRect(g.winX, g.winY, g.sideW, g.winH,
                     THEME_RADIUS_WIN * g.scale, COL_SIDEBAR);
    float fs = THEME_FONT_ICON * g.scale;
    if (fs < 10.0f) fs = 10.0f;
    for (int i = 0; i < g_categoryCount; ++i) {
        float cy = g.winY + g.headH * 0.5f + i * g.headH;
        bool selCat = (i == g_cat && g_depth == 0);
        if (selCat)
            Render_RoundRect(g.winX + 6.0f * g.scale, cy - g.headH * 0.35f,
                             g.sideW - 12.0f * g.scale, g.headH * 0.7f,
                             8.0f * g.scale, COL_ROW_SEL);
        float tw = Render_TextWidth(g_categories[i].icon, fs);
        Render_Text(g.winX + (g.sideW - tw) * 0.5f,
                    cy - fs * 3.5f, g_categories[i].icon,
                    selCat ? COL_ACCENT : COL_DIM, fs);
    }
}

static void DrawFooter(const Geo& g) {
    float fs = THEME_FONT_FOOTER * g.scale;
    if (fs < 8.0f) fs = 8.0f;
    float y = g.winY + g.winH - fs * 7.0f - 8.0f * g.scale;
    Render_Text(g.winX + g.sideW + g.pad, y,
                "CROSS SELECT   CIRCLE BACK   OPTIONS CLOSE", COL_DIM, fs);

    if (Mods::debug) {
        static uint64_t s_acc = 0, s_last = 0;
        static uint32_t s_n = 0;
        static char buf[40] = "...";
        uint64_t now = sceKernelGetProcessTime();
        if (s_last) s_acc += now - s_last;
        s_last = now;
        if (++s_n >= 30 && s_acc) {
            uint32_t fps = (uint32_t)((uint64_t)s_n * 1000000ull / (s_acc / s_n));
            size_t k = 0;
            buf[k++]='F'; buf[k++]='P'; buf[k++]='S'; buf[k++]=' ';
            if (fps > 999) fps = 999;
            char d[4]; int dn = 0;
            if (fps == 0) d[dn++] = '0';
            while (fps) { d[dn++] = (char)('0' + fps % 10); fps /= 10; }
            while (dn) buf[k++] = d[--dn];
            buf[k++]=' '; buf[k++]='S'; buf[k++]=' ';
            uint32_t sc = (uint32_t)(g.scale * 100.0f);
            buf[k++]=(char)('0'+(sc/100)%10); buf[k++]='.';
            buf[k++]=(char)('0'+(sc/10)%10); buf[k++]=(char)('0'+sc%10);
            buf[k]=0;
            s_n = 0; s_acc = 0;
        }
        Render_Text(g.winX + g.sideW + g.pad, y - fs * 9.0f, buf, COL_DIM, fs);
    }
}

void Menu_Draw() {
    FadeTick();
    if (g_alpha <= 0.0f) return;            // fully faded - draw nothing
    if (!Menu_IsOpen() && g_alpha <= 0.0f) return;
    g_ma = g_alpha;

    Geo g;
    Geo_Calc(g);

    Render_RoundRect(g.winX, g.winY, g.winW, g.winH,
                     THEME_RADIUS_WIN * g.scale, COL_BG);
    DrawSidebar(g);
    Render_Rect(g.winX + g.sideW, g.winY, g.winW - g.sideW, g.headH, COL_HEADER);
    DrawHeader(g);

    if (g_depth == 0) {
        DrawRows(g, RootItems(), RootCount(), g_rootSel, g_rootScroll);
    } else {
        DrawRows(g, g_stack[g_depth].items, g_stack[g_depth].count,
                 g_stack[g_depth].sel, g_stack[g_depth].scroll);
    }

    DrawFooter(g);

    if (g_toast[0] && sceKernelGetProcessTime() < g_toastUntil) {
        float fs = 13.0f * g.scale;
        if (fs < 8.0f) fs = 8.0f;
        float tw = Render_TextWidth(g_toast, fs) + g.pad * 2.0f;
        float tx = g.winX + g.winW - tw;
        float ty = g.winY + g.winH + 10.0f * g.scale;
        Render_RoundRect(tx, ty, tw, fs * 7.0f + g.pad, 8.0f * g.scale, COL_TOAST);
        Render_Text(tx + g.pad, ty + g.pad * 0.5f, g_toast, COL_TEXT, fs);
    }
}
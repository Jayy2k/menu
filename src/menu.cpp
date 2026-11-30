// MENU LOGIC + DRAWING. Input arrives from pad.cpp via Menu_Input().
// Sections: [A] node tree  [B] navigation state  [C] input logic  [D] drawing.
#include "menu.h"
#include "mods.h"
#include "render.h"
#include "pad.h"
#include "keyboard.h"

#include <string.h>

// ---------------------------------------------------------------------------
// [A] NODE TREE -- EDIT THIS PART TO ADD CONTENT
// ---------------------------------------------------------------------------
enum NodeType { NT_SUBMENU, NT_TOGGLE, NT_ACTION, NT_TEXT };

struct Node {
    NodeType       type;
    const char*    label;
    volatile bool* flag;                    // NT_TOGGLE: variable to flip
    void         (*onToggle)(bool);         // NT_TOGGLE: optional callback
    void         (*onAction)();             // NT_ACTION: callback
    void         (*onText)(const char*);    // NT_TEXT: gets keyboard result
    Node*          children;                // NT_SUBMENU
    int            count;
    float          anim;                    // switch animation 0..1 (leave 0)
};

// Item macros, used inside any `static Node name[] = { ... };`
//   SUBMENU("Label", otherArray)          opens otherArray (nest freely)
//   TOGGLE ("Label", &Mods::flag, cb)     switch; cb is void(bool) or nullptr
//   ACTION ("Label", fn)                  fn is void()
//   TEXTIN ("Label", fn)                  opens keyboard; fn(const char*)
#define SUBMENU(label, arr) { NT_SUBMENU, label, nullptr, nullptr, nullptr, nullptr, arr, (int)(sizeof(arr)/sizeof(arr[0])), 0.0f }
#define TOGGLE(label, flag, cb) { NT_TOGGLE, label, flag, cb, nullptr, nullptr, nullptr, 0, 0.0f }
#define ACTION(label, fn)  { NT_ACTION, label, nullptr, nullptr, fn, nullptr, nullptr, 0, 0.0f }
#define TEXTIN(label, fn)  { NT_TEXT, label, nullptr, nullptr, nullptr, fn, nullptr, 0, 0.0f }

enum Icon { ICON_PLAYER, ICON_SETTINGS };

struct Category {
    const char* name;
    Icon        icon;
    Node*       items;
    int         count;
};

// ---- Wrapper actions (replace with real ones) ------------------------------
static void Anim_Dance()      { Mods_PlayAnim("dance"); }
static void Anim_Sit()        { Mods_PlayAnim("sit"); }
static void Scen_Smoke()      { Mods_PlayScenario("smoke"); }
static void Scen_Musician()   { Mods_PlayScenario("musician"); }
static void Model_PresetA()   { Mods_SetModel("preset_a"); }

// ---- Submenus: DEFINE DEEPEST FIRST, parents reference them ----------------
static Node g_modelPresets[] = {
    ACTION("Preset A", Model_PresetA),
};

static Node g_modelMenu[] = {
    TEXTIN ("Enter Model Name", Mods_SetModel),
    SUBMENU("Presets", g_modelPresets),            // nested submenu example
};

static Node g_animMenu[] = {
    ACTION("Dance", Anim_Dance),
    ACTION("Sit",   Anim_Sit),
};

static Node g_scenMenu[] = {
    ACTION("Smoke",    Scen_Smoke),
    ACTION("Musician", Scen_Musician),
};

// ---- Category: PLAYER ------------------------------------------------------
static Node g_playerItems[] = {
    SUBMENU("Model Changer", g_modelMenu),
    SUBMENU("Animations",    g_animMenu),
    SUBMENU("Scenarios",     g_scenMenu),
    TOGGLE ("Godmode",       &Mods::godmode,     Mods_OnGodmode),
    TOGGLE ("Ragdoll",       &Mods::ragdoll,     Mods_OnRagdoll),
    TOGGLE ("Invisibility",  &Mods::invisible,   Mods_OnInvisible),
    TOGGLE ("Super Jump",    &Mods::superJump,   Mods_OnSuperJump),
    TOGGLE ("Never Wanted",  &Mods::neverWanted, Mods_OnNeverWanted),
};

// ---- Category: SETTINGS ----------------------------------------------------
static Node g_settingsItems[] = {
    TOGGLE("Crosshair",     &Mods::crosshair, nullptr),
    TOGGLE("Debug Overlay", &Mods::debug,     nullptr),
};

// ---- Sidebar categories. ADD A MAIN CATEGORY BY ADDING A LINE HERE ---------
#define CAT(name, icon, arr) { name, icon, arr, (int)(sizeof(arr)/sizeof(arr[0])) }
static Category g_cats[] = {
    CAT("PLAYER",   ICON_PLAYER,   g_playerItems),
    CAT("SETTINGS", ICON_SETTINGS, g_settingsItems),
};
static const int kCatCount = (int)(sizeof(g_cats)/sizeof(g_cats[0]));

// ---------------------------------------------------------------------------
// [B] NAVIGATION STATE
// ---------------------------------------------------------------------------
static const int kMaxDepth = 8;

static volatile bool g_open = false;
static int   g_cat   = 0;
static int   g_depth = 0;              // 0 = category root
static Node* g_list [kMaxDepth];
static int   g_cnt  [kMaxDepth];
static int   g_sel  [kMaxDepth];
static int   g_scrl [kMaxDepth];
static const char* g_title[kMaxDepth];
static int   g_toast = 0;

static void LoadCategory(int c)
{
    g_cat = c;
    g_depth = 0;
    g_list[0]  = g_cats[c].items;
    g_cnt[0]   = g_cats[c].count;
    g_sel[0]   = 0;
    g_scrl[0]  = 0;
    g_title[0] = g_cats[c].name;
}

void Menu_Toggle()
{
    g_open = !g_open;
    if (g_open && !g_list[0]) LoadCategory(g_cat);
}

bool Menu_IsOpen() { return g_open; }

void Menu_Reset()
{
    g_open = false;
    LoadCategory(0);
}

// ---------------------------------------------------------------------------
// [C] INPUT LOGIC
// ---------------------------------------------------------------------------
static void Push(Node* n)
{
    if (g_depth + 1 >= kMaxDepth) return;
    g_depth++;
    g_list[g_depth]  = n->children;
    g_cnt[g_depth]   = n->count;
    g_sel[g_depth]   = 0;
    g_scrl[g_depth]  = 0;
    g_title[g_depth] = n->label;
}

static void Activate(Node& n)
{
    switch (n.type) {
    case NT_SUBMENU: Push(&n); break;
    case NT_TOGGLE:
        if (n.flag) {
            *n.flag = !*n.flag;
            if (n.onToggle) n.onToggle(*n.flag);
        }
        break;
    case NT_ACTION:
        if (n.onAction) n.onAction();
        break;
    case NT_TEXT:
        if (!Keyboard_Open(n.label, "", n.onText))
            g_toast = 180;
        break;
    }
}

void Menu_Input(uint32_t pressed)
{
    if (Keyboard_IsOpen()) return;

    int d = g_depth;
    int cnt = g_cnt[d];

    if (cnt > 0) {
        if (pressed & PAD_BTN_UP)   g_sel[d] = (g_sel[d] + cnt - 1) % cnt;
        if (pressed & PAD_BTN_DOWN) g_sel[d] = (g_sel[d] + 1) % cnt;
    }

    if (d == 0) {
        if (pressed & PAD_BTN_LEFT)  LoadCategory((g_cat + kCatCount - 1) % kCatCount);
        if (pressed & PAD_BTN_RIGHT) LoadCategory((g_cat + 1) % kCatCount);
    }

    if ((pressed & PAD_BTN_CROSS) && cnt > 0)
        Activate(g_list[d][g_sel[d]]);

    if (pressed & PAD_BTN_CIRCLE) {
        if (g_depth > 0) g_depth--;
        else g_open = false;
    }
    if (pressed & PAD_BTN_OPTIONS)
        g_open = false;
}

// ---------------------------------------------------------------------------
// [D] DRAWING (colors are ABGR: 0xAABBGGRR)
// ---------------------------------------------------------------------------
#define COL_WINDOW   0xF00C0A0Bu
#define COL_SIDEBAR  0xF0100C0Eu
#define COL_PILL     0xFF20181Au
#define COL_PILL_SEL 0xFF4A2A3Cu
#define COL_ACCENT   0xFFFF508Au   // purple (RGB 138,80,255)
#define COL_TEXT     0xFFF2F0F0u
#define COL_DIM      0xFFA59696u
#define COL_SW_OFF   0xFF3A2E30u
#define COL_KNOB     0xFFFFFFFFu

static void DrawIcon(Icon ic, float cx, float cy, float s, uint32_t col, uint32_t bg)
{
    switch (ic) {
    case ICON_PLAYER:
        Render_RoundRect(cx - s*0.17f, cy - s*0.40f, s*0.34f, s*0.34f, s*0.17f, col);
        Render_RoundRect(cx - s*0.32f, cy - s*0.00f, s*0.64f, s*0.40f, s*0.18f, col);
        break;
    case ICON_SETTINGS:
        Render_RoundRect(cx - s*0.30f, cy - s*0.30f, s*0.60f, s*0.60f, s*0.30f, col);
        Render_RoundRect(cx - s*0.13f, cy - s*0.13f, s*0.26f, s*0.26f, s*0.13f, bg);
        Render_Rect(cx - s*0.05f, cy - s*0.42f, s*0.10f, s*0.14f, col);
        Render_Rect(cx - s*0.05f, cy + s*0.28f, s*0.10f, s*0.14f, col);
        Render_Rect(cx - s*0.42f, cy - s*0.05f, s*0.14f, s*0.10f, col);
        Render_Rect(cx + s*0.28f, cy - s*0.05f, s*0.14f, s*0.10f, col);
        break;
    }
}

static uint32_t Lerp(uint32_t a, uint32_t b, float t)
{
    uint32_t r = 0;
    for (int sh = 0; sh < 32; sh += 8) {
        float ca = (float)((a >> sh) & 0xFF), cb = (float)((b >> sh) & 0xFF);
        r |= ((uint32_t)(ca + (cb - ca) * t) & 0xFF) << sh;
    }
    return r;
}

static void DrawSwitch(float x, float y, float w, float h, float t)
{
    Render_RoundRect(x, y, w, h, h * 0.5f, Lerp(COL_SW_OFF, COL_ACCENT, t));
    float k = h - 6.0f;
    Render_RoundRect(x + 3.0f + (w - k - 6.0f) * t, y + 3.0f, k, k, k * 0.5f, COL_KNOB);
}

void Menu_Draw()
{
    Keyboard_Poll();

    const float sw = (float)Render_Width();
    const float sh = (float)Render_Height();
    float S = sh / 1080.0f;
    if (S < 0.5f) S = 0.5f;
    float px = (float)(int)(2.0f * S + 0.5f);
    if (px < 1.0f) px = 1.0f;
    const float textH = 7.0f * px;

    const float W = 980.0f * S, H = 640.0f * S;
    const float X = (sw - W) * 0.5f, Y = (sh - H) * 0.5f;
    const float sideW = 76.0f * S, headH = 60.0f * S;

    Render_RoundRect(X, Y, W, H, 14.0f * S, COL_WINDOW);
    Render_RoundRect(X, Y, sideW, H, 14.0f * S, COL_SIDEBAR);
    Render_Rect(X + sideW - 2.0f, Y + 12.0f * S, 2.0f, H - 24.0f * S, 0xFF2A1E22u);
    Render_Rect(X + sideW, Y + headH, W - sideW - 14.0f * S, 2.0f, COL_ACCENT);

    {
        const char* t = "MENU";   // rename to taste
        float tw = Render_TextWidth(t, px * 1.5f);
        Render_Text(X + sideW + (W - sideW - tw) * 0.5f, Y + (headH - 7.0f * px * 1.5f) * 0.5f,
                    t, COL_TEXT, px * 1.5f);
    }

    for (int i = 0; i < kCatCount; i++) {
        float bx = X + 10.0f * S, by = Y + 18.0f * S + i * 64.0f * S;
        float bs = 56.0f * S;
        bool active = (i == g_cat);
        if (active) {
            Render_RoundRect(bx, by, bs, bs, 12.0f * S, COL_PILL_SEL);
            Render_RoundRect(X + 2.0f, by + 10.0f * S, 4.0f * S, bs - 20.0f * S, 2.0f * S, COL_ACCENT);
        }
        DrawIcon(g_cats[i].icon, bx + bs * 0.5f, by + bs * 0.5f, 30.0f * S,
                 active ? COL_ACCENT : COL_DIM, active ? COL_PILL_SEL : COL_SIDEBAR);
    }

    {
        float bx = X + sideW + 24.0f * S, by = Y + headH + 14.0f * S;
        for (int i = 0; i <= g_depth; i++) {
            const char* t = g_title[i];
            Render_Text(bx, by, t, i == g_depth ? COL_TEXT : COL_DIM, px);
            bx += Render_TextWidth(t, px);
            if (i < g_depth) { Render_Text(bx, by, " > ", COL_ACCENT, px); bx += Render_TextWidth(" > ", px); }
        }
    }

    const float rowH = 46.0f * S, gap = 8.0f * S;
    const float listX = X + sideW + 24.0f * S;
    const float listW = W - sideW - 24.0f * S - 28.0f * S;
    const float listY = Y + headH + 14.0f * S + textH + 16.0f * S;
    const float footH = 34.0f * S;
    int visible = (int)((Y + H - footH - listY) / (rowH + gap));
    if (visible < 1) visible = 1;

    int d = g_depth, cnt = g_cnt[d], sel = g_sel[d];
    if (sel < g_scrl[d]) g_scrl[d] = sel;
    if (sel >= g_scrl[d] + visible) g_scrl[d] = sel - visible + 1;
    int first = g_scrl[d];

    for (int i = 0; i < visible && first + i < cnt; i++) {
        Node& n = g_list[d][first + i];
        float ry = listY + i * (rowH + gap);
        bool isSel = (first + i == sel);

        Render_RoundRect(listX, ry, listW, rowH, rowH * 0.5f, isSel ? COL_PILL_SEL : COL_PILL);
        if (isSel)
            Render_RoundRect(listX + 10.0f * S, ry + rowH * 0.25f, 4.0f * S, rowH * 0.5f, 2.0f * S, COL_ACCENT);

        Render_Text(listX + 28.0f * S, ry + (rowH - textH) * 0.5f, n.label,
                    isSel ? COL_TEXT : COL_DIM, px);

        float rx = listX + listW - 24.0f * S;
        if (n.type == NT_TOGGLE && n.flag) {
            float target = *n.flag ? 1.0f : 0.0f;
            n.anim += (target - n.anim) * 0.3f;
            float swW = 54.0f * S, swH = 26.0f * S;
            DrawSwitch(rx - swW, ry + (rowH - swH) * 0.5f, swW, swH, n.anim);
        } else if (n.type == NT_SUBMENU) {
            Render_Text(rx - Render_TextWidth(">", px), ry + (rowH - textH) * 0.5f, ">", COL_ACCENT, px);
        } else if (n.type == NT_TEXT) {
            Render_Text(rx - Render_TextWidth("...", px), ry + (rowH - textH) * 0.5f, "...", COL_ACCENT, px);
        }
    }

    if (cnt > visible) {
        float trackH = visible * (rowH + gap) - gap;
        float thumbH = trackH * visible / cnt;
        float thumbY = listY + (trackH - thumbH) * first / (cnt - visible);
        Render_RoundRect(X + W - 16.0f * S, thumbY, 4.0f * S, thumbH, 2.0f * S, COL_ACCENT);
    }

    float fy = Y + H - footH + (footH - textH) * 0.5f;
    if (g_toast > 0) {
        g_toast--;
        Render_Text(X + sideW + 24.0f * S, fy, "KEYBOARD UNAVAILABLE", COL_ACCENT, px);
    } else {
        Render_Text(X + sideW + 24.0f * S, fy,
                    d == 0 ? "X SELECT   O CLOSE   </> CATEGORY" : "X SELECT   O BACK",
                    COL_DIM, px);
    }
}

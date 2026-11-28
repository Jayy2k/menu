#include "menu.h"
#include "render.h"
#include <string.h>
#include <orbis/ScePad.h>

#define COL_BG      0xE0101014u
#define COL_BORDER  0xFF39C0FFu
#define COL_TEXT    0xFFFFFFFFu
#define COL_DIM     0xFF9098A0u
#define COL_SEL     0xFF204A66u
#define COL_ON      0xFF54D65Fu
#define COL_OFF     0xFF9A4444u

namespace Mods {
    bool health = false;
    bool ammo   = false;
    bool money  = false;
    bool speed  = false;
    bool noclip = false;
    bool debug  = false;
}

static bool g_open = false;
static int  g_sel = 0;

struct Item {
    const char* label;
    bool*       flag;    // nullptr => action
    void      (*action)();
};

static void Act_Teleport() { /* write your teleport here */ }
static void Act_Reload()   { /* re-read offsets / pointers */ }
static void Act_Close()    { g_open = false; }

static Item g_items[] = {
    { "INFINITE HEALTH",   &Mods::health, nullptr },
    { "INFINITE AMMO",     &Mods::ammo,   nullptr },
    { "INFINITE MONEY",    &Mods::money,  nullptr },
    { "SPEED MULTIPLIER",  &Mods::speed,  nullptr },
    { "NO CLIP",           &Mods::noclip, nullptr },
    { "DEBUG OVERLAY",     &Mods::debug,  nullptr },
    { "TELEPORT TO MARKER", nullptr,      Act_Teleport },
    { "RELOAD OFFSETS",    nullptr,      Act_Reload },
    { "CLOSE MENU",        nullptr,      Act_Close },
};

static const int kCount = (int)(sizeof(g_items) / sizeof(g_items[0]));

void Menu_Toggle() { g_open = !g_open; }
bool Menu_IsOpen() { return g_open; }
void Menu_Reset()  { g_open = false; g_sel = 0; }

void Menu_Input(uint32_t p)
{
    if (p & SCE_PAD_BUTTON_UP)   g_sel = (g_sel + kCount - 1) % kCount;
    if (p & SCE_PAD_BUTTON_DOWN) g_sel = (g_sel + 1) % kCount;
    if (p & (SCE_PAD_BUTTON_CROSS | SCE_PAD_BUTTON_CIRCLE)) {
        Item& it = g_items[g_sel];
        if (it.flag) *it.flag = !*it.flag;
        else if (it.action) it.action();
    }
    if (p & SCE_PAD_BUTTON_OPTIONS) g_open = false;
}

void Menu_Draw()
{
    const float x = 80, y = 80, w = 420, rowH = 26;
    const float h = 70 + rowH * kCount;

    Render_Rect(x, y, w, h, COL_BG);
    Render_Rect(x, y, w, 2, COL_BORDER);
    Render_Rect(x, y + h - 2, w, 2, COL_BORDER);
    Render_Rect(x, y, 2, h, COL_BORDER);
    Render_Rect(x + w - 2, y, 2, h, COL_BORDER);

    Render_Text(x + 14, y + 12, "TEST MOD MENU", COL_BORDER, 2);
    Render_Text(x + 14, y + 36, "BUILD 001", COL_DIM, 1);

    float ry = y + 60;
    for (int i = 0; i < kCount; i++) {
        if (i == g_sel) Render_Rect(x + 6, ry - 4, w - 12, rowH - 2, COL_SEL);
        Render_Text(x + 14, ry, g_items[i].label, i == g_sel ? COL_TEXT : COL_DIM, 2);
        if (g_items[i].flag)
            Render_Text(x + w - 60, ry, *g_items[i].flag ? "ON" : "OFF",
                        *g_items[i].flag ? COL_ON : COL_OFF, 2);
        ry += rowH;
    }

    Render_Text(x + 14, y + h - 22, "X SELECT   O/OPTIONS CLOSE", COL_DIM, 1);
}
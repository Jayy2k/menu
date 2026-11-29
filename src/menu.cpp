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
    volatile bool health = false;
    volatile bool ammo   = false;
    volatile bool money  = false;
    volatile bool speed  = false;
    volatile bool noclip = false;
    volatile bool debug  = false;
}

static volatile bool g_open = false;
static volatile int  g_sel  = 0;

struct Item {
    const char*    label;
    volatile bool* flag;     // nullptr => action
    void         (*action)();
};

static void Act_Teleport() { /* write your teleport here */ }
static void Act_Reload()   { /* re-read offsets / pointers */ }
static void Act_Close()    { g_open = false; }

static Item g_items[] = {
    { "INFINITE HEALTH",    &Mods::health, nullptr },
    { "INFINITE AMMO",      &Mods::ammo,   nullptr },
    { "INFINITE MONEY",     &Mods::money,  nullptr },
    { "SPEED MULTIPLIER",   &Mods::speed,  nullptr },
    { "NO CLIP",            &Mods::noclip, nullptr },
    { "DEBUG OVERLAY",      &Mods::debug,  nullptr },
    { "TELEPORT TO MARKER", nullptr,       Act_Teleport },
    { "RELOAD OFFSETS",     nullptr,       Act_Reload },
    { "CLOSE MENU",         nullptr,       Act_Close },
};

static const int kCount = (int)(sizeof(g_items) / sizeof(g_items[0]));

void Menu_Toggle() { g_open = !g_open; }
bool Menu_IsOpen() { return g_open; }
void Menu_Reset()  { g_open = false; g_sel = 0; }

void Menu_Input(uint32_t p)
{
    int sel = g_sel;
    if (p & SCE_PAD_BUTTON_UP)   sel = (sel + kCount - 1) % kCount;
    if (p & SCE_PAD_BUTTON_DOWN) sel = (sel + 1) % kCount;
    g_sel = sel;

    if (p & SCE_PAD_BUTTON_CROSS) {
        Item& it = g_items[sel];
        if (it.flag) *it.flag = !*it.flag;
        else if (it.action) it.action();
    }
    if (p & (SCE_PAD_BUTTON_CIRCLE | SCE_PAD_BUTTON_OPTIONS))
        g_open = false;
}

void Menu_Draw()
{
    const float x = 80, y = 80, w = 420, rowH = 26;
    const float h = 96 + rowH * kCount;
    const int sel = g_sel;

    Render_Rect(x, y, w, h, COL_BG);
    Render_Rect(x, y, w, 2, COL_BORDER);
    Render_Rect(x, y + h - 2, w, 2, COL_BORDER);
    Render_Rect(x, y, 2, h, COL_BORDER);
    Render_Rect(x + w - 2, y, 2, h, COL_BORDER);

    Render_Text(x + 14, y + 12, "TEST MOD MENU", COL_BORDER, 2);
    Render_Text(x + 14, y + 36, "BUILD 001", COL_DIM, 1);

    float ry = y + 60;
    for (int i = 0; i < kCount; i++) {
        if (i == sel) Render_Rect(x + 6, ry - 4, w - 12, rowH - 2, COL_SEL);
        Render_Text(x + 14, ry, g_items[i].label, i == sel ? COL_TEXT : COL_DIM, 2);
        if (g_items[i].flag) {
            bool on = *g_items[i].flag;
            Render_Text(x + w - 60, ry, on ? "ON" : "OFF", on ? COL_ON : COL_OFF, 2);
        }
        ry += rowH;
    }

    Render_Text(x + 14, y + h - 22, "X SELECT   O/OPTIONS CLOSE", COL_DIM, 1);
}
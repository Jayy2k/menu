#include "menu.h"
#include "render.h"
#include "pad.h"

#include <string.h>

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
    volatile bool debug  = true;
}

static volatile bool g_open = false;
static volatile int g_sel = 0;

struct Item {
    const char* label;
    volatile bool* flag;
    void (*action)();
};

static void Act_Teleport()
{
}

static void Act_Reload()
{
}

static void Act_Close()
{
    g_open = false;
}

static Item g_items[] = {
    { "TEST OPTION 1", &Mods::health, nullptr },
    { "TEST OPTION 2", &Mods::ammo, nullptr },
    { "TEST OPTION 3", &Mods::money, nullptr },
    { "TEST OPTION 4", &Mods::speed, nullptr },
    { "TEST OPTION 5", &Mods::noclip, nullptr },
    { "DEBUG OVERLAY", &Mods::debug, nullptr },
    { "TEST ACTION", nullptr, Act_Reload },
    { "CLOSE MENU", nullptr, Act_Close },
};

static const int kCount =
    (int)(sizeof(g_items) / sizeof(g_items[0]));

void Menu_Toggle()
{
    g_open = !g_open;
}

bool Menu_IsOpen()
{
    return g_open;
}

void Menu_Reset()
{
    g_open = false;
    g_sel = 0;
}

void Menu_Input(uint32_t pressed)
{
    int sel = g_sel;

    if (pressed & PAD_BTN_UP)
        sel = (sel + kCount - 1) % kCount;

    if (pressed & PAD_BTN_DOWN)
        sel = (sel + 1) % kCount;

    g_sel = sel;

    if (pressed & PAD_BTN_CROSS) {
        Item& item = g_items[sel];

        if (item.flag != nullptr)
            *item.flag = !*item.flag;
        else if (item.action != nullptr)
            item.action();
    }

    if (pressed & (PAD_BTN_CIRCLE | PAD_BTN_OPTIONS))
        g_open = false;
}

void Menu_Draw()
{
    const float x = 80.0f;
    const float y = 80.0f;
    const float w = 420.0f;
    const float rowH = 26.0f;
    const float h = 96.0f + rowH * kCount;
    const int sel = g_sel;

    Render_Rect(x, y, w, h, COL_BG);
    Render_Rect(x, y, w, 2.0f, COL_BORDER);
    Render_Rect(x, y + h - 2.0f, w, 2.0f, COL_BORDER);
    Render_Rect(x, y, 2.0f, h, COL_BORDER);
    Render_Rect(x + w - 2.0f, y, 2.0f, h, COL_BORDER);

    Render_Text(
        x + 14.0f,
        y + 12.0f,
        "TEST MENU",
        COL_BORDER,
        2
    );

    Render_Text(
        x + 14.0f,
        y + 36.0f,
        "BUILD 001",
        COL_DIM,
        1
    );

    float ry = y + 60.0f;

    for (int i = 0; i < kCount; i++) {
        if (i == sel) {
            Render_Rect(
                x + 6.0f,
                ry - 4.0f,
                w - 12.0f,
                rowH - 2.0f,
                COL_SEL
            );
        }

        Render_Text(
            x + 14.0f,
            ry,
            g_items[i].label,
            i == sel ? COL_TEXT : COL_DIM,
            2
        );

        if (g_items[i].flag != nullptr) {
            bool on = *g_items[i].flag;

            Render_Text(
                x + w - 60.0f,
                ry,
                on ? "ON" : "OFF",
                on ? COL_ON : COL_OFF,
                2
            );
        }

        ry += rowH;
    }

    Render_Text(
        x + 14.0f,
        y + h - 22.0f,
        "X SELECT   O/OPTIONS CLOSE",
        COL_DIM,
        1
    );
}
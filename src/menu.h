#pragma once
#include <stdint.h>

namespace Mods {
    extern volatile bool crosshair;
    extern volatile bool debug;
}

void Menu_Toggle();
bool Menu_IsOpen();
void Menu_Input(uint32_t pressed);
void Menu_Draw();
void Menu_Reset();

#pragma once
#include <stdint.h>

// Feature flags (defined in mods.cpp). Menu toggles point at these.
namespace Mods {
    extern volatile bool crosshair;
    extern volatile bool debug;
    extern volatile bool godmode;
    extern volatile bool ragdoll;
    extern volatile bool invisible;
    extern volatile bool superJump;
    extern volatile bool neverWanted;
}

void Menu_Toggle();
bool Menu_IsOpen();
void Menu_Input(uint32_t pressed);
void Menu_Draw();
void Menu_Reset();

#pragma once
#include <stdint.h>

void Menu_Toggle();
bool Menu_IsOpen();
void Menu_Input(uint32_t pressed);
void Menu_Draw();
void Menu_Reset();
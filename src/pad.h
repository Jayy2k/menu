#pragma once
#include <stdint.h>

#define PAD_BTN_L3       0x00000002u
#define PAD_BTN_R3       0x00000004u
#define PAD_BTN_OPTIONS  0x00000008u
#define PAD_BTN_UP       0x00000010u
#define PAD_BTN_RIGHT    0x00000020u
#define PAD_BTN_DOWN     0x00000040u
#define PAD_BTN_LEFT     0x00000080u
#define PAD_BTN_CIRCLE   0x00002000u
#define PAD_BTN_CROSS    0x00004000u

// Called from the hooked scePadRead / scePadReadState with the game's pad data.
void Pad_Filter(void* padData);

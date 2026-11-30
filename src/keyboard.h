#pragma once
// Text input via the PS4 on-screen keyboard (libSceImeDialog).
// Keyboard_Open returns false if the dialog could not be shown.
// onDone receives the UTF-8 text when the user confirms.
bool Keyboard_Open(const char* title, const char* initial, void (*onDone)(const char*));
bool Keyboard_IsOpen();
void Keyboard_Poll();   // called every frame from Menu_Draw

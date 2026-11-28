#pragma once
#include <stdint.h>

bool Render_Init();
void Render_Begin(int videoOutHandle);
void Render_Rect(float x, float y, float w, float h, uint32_t abgr);
void Render_Text(float x, float y, const char* s, uint32_t abgr, float px);
float Render_TextWidth(const char* s, float px);
void Render_End();
void Render_Shutdown();
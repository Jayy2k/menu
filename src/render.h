#pragma once
#include <stdint.h>

bool  Render_Init();
void  Render_RegisterBuffers(int startIndex, int num, void* const* addrs,
                             uint32_t w, uint32_t h, uint32_t pitch,
                             uint32_t format, uint32_t tiling);
bool  Render_Begin(int videoOutHandle, int bufferIndex);
void  Render_Rect(float x, float y, float w, float h, uint32_t abgr);
void  Render_RoundRect(float x, float y, float w, float h, float r, uint32_t abgr);
void  Render_Text(float x, float y, const char* s, uint32_t abgr, float px);
float Render_TextWidth(const char* s, float px);
void  Render_End();
void  Render_Shutdown();

uint32_t Render_Width();
uint32_t Render_Height();

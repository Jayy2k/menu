#pragma once
#include <stdint.h>

void* Hook_AllocExec(uint32_t size);
bool  Hook_Install(void* target, void* detour, void** original);
void  Hook_Remove(void* target);
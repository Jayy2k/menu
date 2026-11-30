#pragma once
// Game-side effects. Every function is an EMPTY STUB: fill in with your own
// GTA V (CUSA00419 v1.57) offsets / natives. The menu only calls these.

void Mods_OnGodmode(bool on);
void Mods_OnRagdoll(bool on);
void Mods_OnInvisible(bool on);
void Mods_OnSuperJump(bool on);
void Mods_OnNeverWanted(bool on);

void Mods_SetModel(const char* name);      // receives keyboard text
void Mods_PlayAnim(const char* name);
void Mods_PlayScenario(const char* name);

void Mods_Tick();                          // called once per video flip
void Mods_Shutdown();                      // clears all flags on unload

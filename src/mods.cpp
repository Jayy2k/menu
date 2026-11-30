#include "menu.h"
#include "mods.h"

namespace Mods {
    volatile bool crosshair   = false;
    volatile bool debug       = true;
    volatile bool godmode     = false;
    volatile bool ragdoll     = false;
    volatile bool invisible   = false;
    volatile bool superJump   = false;
    volatile bool neverWanted = false;
}

// TODO: implement with your own offsets. The flag in Mods:: is already updated
// when these run; per-frame effects can read the flag in Mods_Tick instead.
void Mods_OnGodmode(bool)     {}
void Mods_OnRagdoll(bool)     {}
void Mods_OnInvisible(bool)   {}
void Mods_OnSuperJump(bool)   {}
void Mods_OnNeverWanted(bool) {}

void Mods_SetModel(const char*)     {}
void Mods_PlayAnim(const char*)     {}
void Mods_PlayScenario(const char*) {}

void Mods_Tick()
{
    // TODO: per-frame effects, e.g. if (Mods::superJump) { ... }
}

void Mods_Shutdown()
{
    Mods::godmode = Mods::ragdoll = Mods::invisible = false;
    Mods::superJump = Mods::neverWanted = false;
    Mods_OnGodmode(false);
    Mods_OnRagdoll(false);
    Mods_OnInvisible(false);
    Mods_OnSuperJump(false);
    Mods_OnNeverWanted(false);
}

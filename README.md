# GTA V PS4 menu plugin (CUSA00419 v1.57, OpenOrbis PRX)

Cherax-inspired menu: dark window, left icon sidebar, purple accents, pill
rows, animated toggle switches. This ZIP contains the changed/new files.
Unchanged files from your repo (font.*, hook.*, sysdefs.h, Makefile, smoke/,
.github/, src/shaders/) stay as they are. Copy `src/` and this README over
your repo.

## Build
    make OO_PS4_TOOLCHAIN=/path/to/toolchain
    make check OO_PS4_TOOLCHAIN=... CXX=clang++-18 LD=/usr/lib/llvm-18/bin/ld.lld
Output: proxy-v0.01-loaded.prx. The Makefile globs src/*.cpp, so new files
are built automatically.

## First test
On load you get two notifications: hook status, then "fmt 0x... tile 0x...".
tile 0x00000001 = linear (menu can draw). Anything else = tiled buffers,
which Render_Begin rejects; the menu will not appear.

## Controls
Open: hold D-pad Down + Cross. Up/Down move (hold repeats). Left/Right switch
category at the root. Cross select/enter/toggle. Circle back/close.

## Files
- pad.cpp      input only (combo, hold-repeat, swallow game input)
- menu.cpp     tree [A], state [B], input logic [C], drawing [D]
- render.cpp   rect, rounded rect, text
- mods.cpp     feature flags + EMPTY game-effect stubs, Mods_Tick
- keyboard.cpp libSceImeDialog keyboard (stub if <orbis/ImeDialog.h> missing)

## Add a main category
In menu.cpp: define `static Node g_my[] = {...};` then add
`CAT("NAME", ICON_PLAYER, g_my),` to g_cats. New icon: add an enum value and
a case in DrawIcon.

## Add a submenu (nesting is the same)
Define the child array ABOVE the parent:
    static Node g_child[]  = { ACTION("Do thing", MyFn) };
    static Node g_parent[] = { SUBMENU("Open child", g_child) };

## Add a toggle with a switch
1. Add `volatile bool myFlag` to namespace Mods in menu.h and mods.cpp.
2. Optional: `void Mods_OnMyFlag(bool)` in mods.h/.cpp.
3. In any array: `TOGGLE("My Option", &Mods::myFlag, Mods_OnMyFlag),`
   (nullptr for no callback). Per-frame logic goes in Mods_Tick().

## Text input
`TEXTIN("Label", fn)` opens the PS4 keyboard and calls fn(const char*).

## Not done
All Mods_* game effects are empty: fill in with your v1.57 natives/offsets.

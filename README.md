# BLOCKBOUND — Endless Wilds

A compact offline 3D voxel survival sandbox for Windows and Android. Built in C with [raylib 6.2](https://github.com/raysan5/raylib). Terrain is generated from world coordinates and streamed in chunks as you explore.

## Features
- Procedural, effectively endless terrain with chunk streaming
- Pixel-art textures for grass, dirt, stone, sand, wood, leaves, planks, and crafting tables (generated locally)
- Procedural trees with trunks and leaf canopies
- First-person movement, jumping, mining, and block placement
- Hotbar, block inventory, and basic crafting
- Craft planks from logs, sticks from planks, a crafting table, and a wooden pickaxe
- Desktop keyboard/mouse controls and Android touch controls
- Fully offline at runtime; no external asset pack or network connection required

## Controls

**Windows:** WASD move, mouse look, Space jump, left click mine, right click place, mouse wheel or 1–8 select hotbar, E opens crafting, Escape closes crafting, F1 toggles help.

**Android:** Landscape orientation. Left touch area moves, drag on the right side to look, and use Mine, Place, Jump, and Craft buttons.

## Build

The GitHub Actions workflow fetches official raylib 6.2 source, builds the Windows executable, and compiles an Android APK with the Android NDK. It publishes both installable files and a combined ZIP to the latest GitHub Release and uploads them as an Actions artifact.

For a local Windows build, clone raylib 6.2 into `raylib/`, install CMake and a C compiler, then run:

```powershell
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

For Android, install Android SDK/NDK and CMake 3.22.1, clone raylib 6.2 into `app/src/main/cpp/raylib/`, then run `gradle :app:assembleDebug`.

## Third-party code

raylib is fetched at build time from its official repository and is licensed under zlib/libpng. Game code and runtime-generated textures in this project are original.

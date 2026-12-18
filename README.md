# Orbit 3D Calculator

A small native Windows scientific calculator with a raised, 3D-style interface. It is written in C++ using the Windows API and GDI, so it does not need Electron, Python, a browser runtime, or an internet connection.

## Features

- 3D-inspired raised keys, shadows, bevels, and a dark display panel
- Standard arithmetic, parentheses, powers, percentages, and sign toggle
- Scientific functions: sin, cos, tan, square root, square, reciprocal, ln, and log
- Pi constant
- Keyboard support: digits, `+`, `-`, `*`, `/`, `^`, parentheses, `%`, Enter, Backspace, Delete, and Escape
- Expression parsing with divide-by-zero and invalid-math checks
- Resizable window and high-DPI font scaling
- Fully offline; no external assets or runtime dependencies

**Trigonometry uses radians.**

## Download the Windows executable

Every push to `main` and every manual workflow run builds an x64 Windows executable. Open the repository's **Releases** page and download the newest `Orbit3DCalculator.exe` (or the ZIP). The workflow also saves both files as a downloadable Actions artifact.

## Build it yourself

Open an x64 Native Tools Command Prompt for Visual Studio with the C++ desktop workload installed, then run:

```bat
cl /nologo /std:c++17 /utf-8 /EHsc /O1 /Os /MT /GL /Gy /Gw /DNDEBUG /DUNICODE /D_UNICODE calculator.cpp /Fe:Orbit3DCalculator.exe /link /LTCG /OPT:REF /OPT:ICF /INCREMENTAL:NO /SUBSYSTEM:WINDOWS user32.lib gdi32.lib
```

The build uses only Windows system libraries. Link-time optimization and the static runtime are enabled to keep the result compact and avoid requiring users to install a separate C++ runtime.

## Project structure

- `calculator.cpp` — complete native application
- `.github/workflows/build-windows.yml` — Windows x64 build and release workflow

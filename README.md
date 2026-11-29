# Pocket Lo-Fi
Sampler portátil offline para Anbernic RG35XX Pro, inspirado en el flujo SP-404 y la estética M8/Game Boy. Identidad y DSP originales. Sprint 0 en desarrollo, con un ejecutable de diagnóstico headless.

## Inicio
1. Leer AGENTS.md (también aplica a Claude Code).
2. Leer docs/VISION.md, docs/architecture/SYSTEM.md y docs/development/ROADMAP.md.
3. Ejecutar únicamente el Sprint 0 de docs/development/SPRINT_0.md.
4. Registrar firmware, ABI, audio y controles reales antes de prometer compatibilidad.

Objetivo: C++20, CMake, SDL2, desktop primero y Linux ARM según ABI comprobado. Licencia [MIT](LICENSE). No se incluyen samples comerciales ni código de terceros.

Las filosofías híbridas de controles, sampling, groove, FX, mixer, storage y arquitectura están aprobadas. Los valores numéricos y dependencias son objetivos revisables mediante ADR. Ver docs/decisions/README.md.

## Build de diagnóstico
Requiere un compilador C++20, CMake 3.21 o superior y Make. En macOS arm64 se verificó con Apple Clang 21.0.0 y CMake 4.5.1. CMake/CTest (BSD-3-Clause) se usa como herramienta externa. El ejecutable headless usa la biblioteca estándar y no enlaza SDL2. SDL2 2.32.10 (Zlib) está instalada en el host y se evaluará para la ventana en S0-03.

```sh
cmake --preset desktop-debug
cmake --build --preset desktop-debug
ctest --preset desktop-debug
./build/desktop-debug/pocket-lofi --version
```

Usar el mismo flujo con `desktop-release` o `desktop-sanitizers`. El preset de sanitizers activa ASan y UBSan con Clang o GCC compatibles. Los tres presets usan Unix Makefiles.

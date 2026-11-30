# Pocket Lo-Fi
Sampler portátil offline para Anbernic RG35XX Pro, inspirado en el flujo SP-404 y la estética M8/Game Boy. Identidad y DSP originales. Sprint 0 en desarrollo, con una ventana SDL2 de diagnóstico.

## Inicio
1. Leer AGENTS.md (también aplica a Claude Code).
2. Leer docs/VISION.md, docs/architecture/SYSTEM.md y docs/development/ROADMAP.md.
3. Ejecutar únicamente el Sprint 0 de docs/development/SPRINT_0.md.
4. Registrar firmware, ABI, audio y controles reales antes de prometer compatibilidad.

Objetivo: C++20, CMake, SDL2, desktop primero y Linux ARM según ABI comprobado. Licencia [MIT](LICENSE). No se incluyen samples comerciales ni código de terceros.

Las filosofías híbridas de controles, sampling, groove, FX, mixer, storage y arquitectura están aprobadas. Los valores numéricos y dependencias son objetivos revisables mediante ADR. Ver docs/decisions/README.md.

## Build de diagnóstico
Requiere un compilador C++20, CMake 3.21 o superior, Make y SDL2 2.32.10 con su configuración CMake. En macOS arm64 se verificó con Apple Clang 21.0.0 y CMake 4.5.1. CMake/CTest (BSD-3-Clause) se usa como herramienta externa. SDL2 (Zlib) se enlaza con la aplicación para crear la ventana y renderizar. El build toma las paletas JSON de `assets/themes` y valida sus colores antes de incorporarlas al ejecutable.

```sh
cmake --preset desktop-debug
cmake --build --preset desktop-debug
ctest --preset desktop-debug
./build/desktop-debug/pocket-lofi
```

La ventana abre en Amber. Para probar otro tema, ejecutar `./build/desktop-debug/pocket-lofi --theme game-boy`. El ID corresponde al nombre del archivo JSON sin extensión. Un ID ausente o una paleta inválida usa Amber. `--version` mantiene el diagnóstico sin abrir la ventana.

`--perform-dev` abre una primera pantalla Perform para escritorio. J/I/K/L disparan A01–A04 (roles Y/X/B/A). Es un prototipo de interacción: los cuatro pads usan el mismo clip sintético y una sola voz; todavía no importa samples ni representa polifonía.

Usar el mismo flujo con `desktop-release` o `desktop-sanitizers`. El preset de sanitizers activa ASan y UBSan con Clang o GCC compatibles. Los tres presets usan Unix Makefiles.

## Diagnóstico de controles

Empareja el 8BitDo Ultimate C Bluetooth 80NB en macOS y abre la aplicación desde la terminal. La pantalla muestra conexión, nombre, GUID, botones crudos, acciones activas y valores de ambos sticks. La terminal conserva las transiciones de botones y acciones. Si SDL solo expone el mando como joystick crudo, el diagnóstico muestra esos datos y el teclado sigue disponible.

```sh
./build/desktop-debug/pocket-lofi
./build/desktop-debug/pocket-lofi --anbernic-dev
./build/desktop-debug/pocket-lofi --perform-dev
```

`--anbernic-dev` usa el perfil nativo y una ventana fija de 640 × 480 sin solicitar HiDPI. Conserva el lienzo de 320 × 240 y permite usar el mando o el teclado. El modo reproduce las dimensiones y acciones del diagnóstico y deja la validación de firmware, mapeo y rendimiento para la consola.

En el diagnóstico, J/I/K/L corresponden a norte/oeste/sur/este, 1–4 a L1/L2/R1/R2, Shift a Select, Espacio a Start y Esc a Menu. Las flechas controlan la cruceta. WASD y TFGH simulan los sticks. Pulsa P para reproducir un tono de prueba estéreo y V para el WAV PCM16 sintético; la pantalla muestra el formato SDL negociado. Para cambiar la zona muerta o el umbral de pulsación larga, edita los campos `deadzonePercent` y `holdMilliseconds` del perfil correspondiente en `config/devices` y recompila. El diagnóstico clasifica la duración al soltar. Mantener dos controles activa ambas acciones por separado.

Pocket Lo-Fi recuerda la última posición de su ventana. Si es la primera vez que se guarda o la pantalla anterior ya no está disponible, usa la esquina superior derecha cuando hay espacio.

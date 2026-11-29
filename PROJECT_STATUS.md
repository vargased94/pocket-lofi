# Estado de Pocket Lo-Fi

Actualizado el 29 de noviembre de 2026. Sprint activo: **Sprint 0 · Hardware Foundation**. Versión actual: ejecutable de diagnóstico 0.0.1, sin release. Versión objetivo: **0.0.1**.

## Alcance y motores

Sampler portátil nativo, offline y operado con controles físicos. El monolito modular separa el núcleo C++20 de SDL, almacenamiento y UI. Audio usa un reloj por frames, memoria preparada y comunicación SPSC. El worker atiende disco y decodificación; main publica comandos y audio mantiene su propio estado.

| Área | Estado |
|---|---|
| Hybrid Sampling | Especificado. Regiones no destructivas sobre WAV inmutables; perfiles por voz. |
| Hybrid Groove | Especificado. Combina edición por pasos y grabación, swing y microtiming. |
| Hybrid FX | Especificado. DSP original con carácter lo-fi y controles de performance. |
| Hybrid Mixer | Especificado. Canales de pad, dry/buses/master, captura y exportación. |
| Hybrid Storage | Especificado. Portable, Linked y Hybrid, generaciones y un índice reconstruible. |
| Hybrid Modular Architecture | Especificada. Estado editable, runtime y visual separados. |
| Controles y UI | Especificados. Ocho paletas JSON presentes; el ejecutable actual es headless. |

## Entorno y resultados reales

| Comprobación | Resultado |
|---|---|
| Sistema | Darwin arm64, macOS 27.2.1 (26B131). Identificador exacto del equipo sin verificar. |
| CLT y compilador | Command Line Tools seleccionadas con SDK macOS disponible. Apple Clang 21.0.0. |
| SDL2 y Homebrew | SDL2 2.32.10 y Homebrew 5.1.14. Homebrew enumeró paquetes, con avisos de escritura en caché restringida. |
| Construcción | CMake/CTest 4.5.1 (BSD-3-Clause) instalado mediante Homebrew con autorización. Presets Unix Makefiles, con Make de CLT. Ninja y pkg-config no se requieren en S0-02. |
| Git y GitHub CLI | Git 2.54.0 y gh 2.92.0. Historial nuevo inicializado en la rama main. Licencia MIT aprobada para publicación. |
| Linux ARM64 | Clang generó un objeto ELF AArch64. Una prueba con biblioteca estándar falló por ausencia de `<span>` para el target. No se verificó sysroot, enlazador ni SDL2 para el firmware. Docker Desktop figura en el inventario de Homebrew; CLI fuera de PATH y runtime sin comprobar. |
| Prueba nativa | Compilación temporal con `clang++ -std=c++20 -Wall -Wextra -Werror` y flags de `sdl2-config`. Ejecutó `std::span` y leyó SDL 2.32.10 en runtime. |
| Datos | Python validó 8 paletas v1 y 2 configuraciones JSON, incluida la paleta Amber y la relación de escala 2×. |
| Build y hardware | `cmake --preset`, `cmake --build --preset` y `ctest --preset` pasaron para desktop-debug, desktop-release y desktop-sanitizers en macOS arm64. Dos pruebas por preset, versión y uso inválido. Firmware, audio, controles y display de Anbernic pendientes de comprobación física. |

## Decisiones pendientes y riesgos

- [Registro ADR](docs/decisions/README.md) aprueba las filosofías híbridas y deja detalles técnicos como candidatos. MIT aprobada y registrada en ADR-018. Fijar versiones y auditar licencias antes de integrar dependencias.
- [S0-03](docs/development/SPRINT_0.md) pide Amber; [INPUT_UI](docs/engines/INPUT_UI.md) añade ocho temas, cambio en vivo y persistencia. El plan propone cargar y validar las ocho paletas con Amber inicial y aplazar persistencia y selector definitivo.
- [Perfil de dispositivo](config/devices/rg35xxpro.json) declara `aarch64-target`, dos sticks y valores de display/audio como datos sin verificar. La arquitectura del host y un objeto ELF son insuficientes para fijar el ABI de userspace, libc y dependencias del firmware.
- INPUT_UI deja pendientes gestos FILE, umbral de hombros y precedencia de chords. Diagnosticar mapping y releases por separado de esos contratos.
- [SYSTEM](docs/architecture/SYSTEM.md) fija objetivos de audio. Falta precisar qué formatos negociados acepta el diagnóstico, qué convierte fuera del núcleo y cuáles rechaza. S0-06 también requiere acotar el fixture WAV; el plan propone PCM16 para el diagnóstico.
- [STORAGE](docs/engines/STORAGE.md) y [PROJECT_FORMAT](docs/engines/PROJECT_FORMAT.md) dejan pendientes esquema, manifiesto y ubicación del registro de assets. Medir garantías de recuperación reales en el filesystem de destino cuando corresponda.

## Estrategia para Plus

Luna o Sol Medium para trabajo acotado, Sol High para integración y Astra High para revisiones críticas puntuales. Extra High queda reservado para problemas de alto impacto que sigan abiertos. La aceptación técnica sigue definida por las pruebas y la evidencia física.

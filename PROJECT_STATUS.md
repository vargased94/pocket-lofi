# Estado de Pocket Lo-Fi

Actualizado el 30 de noviembre de 2026. Sprint activo: **Sprint 0 · Hardware Foundation**, con un prototipo desktop inicial de Perform. Versión actual: aplicación 0.0.1 en desarrollo, sin release. Versión objetivo: **0.0.1**.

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
| Controles y UI | Ventana SDL2 lógica de 320 × 240 con grid pixel art, Amber y ocho paletas. Diagnóstico de teclado separado de `--perform-dev`, que muestra cuatro pads (A01–A04) y los dispara con J/I/K/L. El prototipo comparte un clip sintético y una voz; falta carga de WAV a pads y voces independientes. El 80BitDo está descartado; validar controles físicos después con la RG35XX Pro. |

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
| Build y hardware | `cmake --preset`, `cmake --build --preset` y `ctest --preset` pasaron para desktop-debug, desktop-release y desktop-sanitizers en macOS arm64. Seis pruebas por preset. Incluyen argumentos, paletas, render/cierre con driver dummy y diagnóstico con teclado simulado y joystick virtual. El smoke test también pasó con el backend nativo de macOS. Firmware, audio, controles y display de Anbernic pendientes de comprobación física. |
| Entorno Windows | Git 2.53.0.windows.3, Node.js 25.9.0/npm 11.12.1, CMake/CTest 4.4.4, Visual Studio Build Tools 2026 18.12.1 (MSVC 19.52.37029.0), Windows SDK 10.0.26100.0 y SDL2 2.32.10 VC x64. Build Debug correcto; CTest 7/7 aprobado. SDL2.dll debe estar en PATH o junto al ejecutable al ejecutar. |
| Diagnóstico USB Windows | Steam cerrado, USB y Bluetooth desconectado. Control Center: Pro Controller · USB; 0/18 botones en reposo, seis botones verificados individualmente y ambos sticks comprobados en cuatro direcciones y de vuelta al centro. SDL normal: CONNECTED / RAW ONLY con botones raw sostenidos en reposo. SDL_JOYSTICK_WGI=0 con HIDAPI y RawInput disponibles: DISCONNECTED / KEYBOARD. joy.cpl no mostró ventana. La pulsación aislada de + en Pocket Lo-Fi dio el mismo resultado aparente que el reposo, según el usuario; no se distinguió una transición útil. Las pruebas no determinan aún si el ruido raw proviene del mando, WGI o la interpretación de SDL. |
| Audio SDL2 Windows | S0-05 y S0-06 completadas en Debug. SDL negoció 48000 Hz, float32, estéreo, 512 frames. El usuario confirmó tono y WAV PCM16 sintético; CTest 7/7. La prueba de audio en la RG35XX Pro sigue pendiente. |

## Decisiones pendientes y riesgos

- [Registro ADR](docs/decisions/README.md) aprueba las filosofías híbridas y deja detalles técnicos como candidatos. MIT aprobada y registrada en ADR-018. Fijar versiones y auditar licencias antes de integrar dependencias.
- [S0-03](docs/development/SPRINT_0.md) pide Amber; [INPUT_UI](docs/engines/INPUT_UI.md) añade ocho temas, cambio en vivo y persistencia. La aplicación valida las paletas al configurar CMake y las incorpora al ejecutable. Se pueden elegir mediante `--theme`; el cambio en vivo y la persistencia quedan pendientes.
- [Perfil de dispositivo](config/devices/rg35xxpro.json) declara `aarch64-target`, dos sticks y valores de display/audio como datos sin verificar. La arquitectura del host y un objeto ELF son insuficientes para fijar el ABI de userspace, libc y dependencias del firmware.
- INPUT_UI deja pendientes gestos FILE, umbral de hombros y precedencia de chords. Diagnosticar mapping y releases por separado de esos contratos.
- [SYSTEM](docs/architecture/SYSTEM.md) fija objetivos de audio. La ruta de diagnóstico convierte PCM16 a float estéreo antes del callback y rechaza RIFF truncado y formatos PCM no admitidos. La negociación y conversión completas del sampler siguen pendientes.
- [STORAGE](docs/engines/STORAGE.md) y [PROJECT_FORMAT](docs/engines/PROJECT_FORMAT.md) dejan pendientes esquema, manifiesto y ubicación del registro de assets. Medir garantías de recuperación reales en el filesystem de destino cuando corresponda.
- El Design Kit v1 completo está archivado en `Pocket-LoFi-Design-Kit-v1/` dentro del repositorio. Tras cerrar S0-04 queda pendiente revisar y extraer toda su información útil al contenido canónico, contrastándola con las especificaciones y ADRs actuales; mockups, fixtures y prototipos conservan el estado indicado en el kit hasta su validación.

## Estrategia para Plus

Luna o Sol Medium para trabajo acotado, Sol High para integración y Astra High para revisiones críticas puntuales. Extra High queda reservado para problemas de alto impacto que sigan abiertos. La aceptación técnica sigue definida por las pruebas y la evidencia física.

En una prueba física en macOS, SDL anunció repetidamente el mismo mando sin registrar pulsaciones del joystick. El diagnóstico permite ahora eventos del mando sin foco y registra desconexiones. La prueba sin el driver HIDAPI de Switch no enumeró el mando. Pendiente repetir con conexión Bluetooth estable o USB y confirmar eventos físicos.

El diagnóstico recuerda la posición de la ventana en las preferencias locales. En la sesión actual no se observaron eventos físicos del 80NB después de reabrir.

En macOS por USB, IOKit reconoce el 80NB como 8BitDo Ultimate C. SDL enumeró el dispositivo como joystick crudo y recibió un evento de hat con `SDL_JOYSTICK_HIDAPI=0 SDL_JOYSTICK_MFI=0`. En la prueba con los drivers predeterminados SDL enumeró cero dispositivos. El mapeo físico sigue pendiente.

Una captura USB con IOHID acotada al 8BitDo y sondeo explícito de SDL encontró el dispositivo (6 ejes, 15 botones y 1 hat), pero no registró cambios de botones ni ejes durante la captura. El valor inicial del hat no confirma una pulsación. El teclado se confirmó por prueba directa del usuario. Queda pendiente comparar con una sesión Bluetooth sin cable.

Investigación USB del 80NB: el dispositivo físico enumeró como `2dc8:3018`. Forzar temporalmente `SDL_GAMECONTROLLERTYPE=0x2dc8/0x3018=SwitchPro` hizo visible un joystick en el conteo de SDL 2.32.10, pero desapareció antes de que SDL pudiera abrirlo. El modo IOKit lo enumera sin eventos físicos verificados. Pendiente probar por Bluetooth con el driver normal y el cable desconectado. [Manual del 80NB](https://download.8bitdo.com/Manual/Controller/Ultimate/Ultimate-C-Bluetooth-Controller.pdf) · [Driver SDL2](https://github.com/libsdl-org/SDL/blob/release-2.32.10/src/joystick/hidapi/SDL_hidapi_switch.c)

Prueba física por Bluetooth: macOS registró 8BitDo UM C NS (2dc8:3018). SDL lo abrió como joystick crudo por IOKit (6 ejes, 16 botones, 1 hat). El usuario confirmó varios intentos de pulsación. No se observaron transiciones de botones ni ejes en el registro de Pocket Lo-Fi ni en la captura IOHID/SDL. El backend predeterminado enumeró cero joysticks y el driver Switch Pro forzado perdió el dispositivo antes de abrirlo.

Prueba nativa de macOS sin SDL: IOHID abrió un dispositivo Bluetooth para el VID/PID del 80NB. GameController no enumeró ningún mando y, durante una captura de 45 segundos, IOHID recibió cero informes y GameController cero callbacks. No se modificó el firmware. Queda pendiente comprobar el mando en una plataforma oficialmente compatible o repetir con un emparejamiento Bluetooth nuevo.

USB directo sin Bluetooth: HIDAPI abrió una sola interfaz del 80NB (2dc8:3018, uso 1/5). La escritura de 64 bytes del comando de estado Switch `80 01` devolvió 64, sin respuesta del mando. La sonda detuvo la inicialización y leyó durante 35 segundos, con cero informes. El descriptor USB del dispositivo declara 0x01/0x02 como entradas y 0x01/0x81 como salidas. El protocolo de activación de este modelo sigue sin verificar. No se modificó el firmware.

Primera inspección en Windows: el Control Center existente mostró `8BitDo Ultimate C 2dc8:3018` como dispositivo en modo no compatible; no mostró un mando conectado porque su driver exige VID/PID Switch `057e:2009`. `pnputil /enum-devices /connected` sí encontró `HID\VID_2DC8&PID_3018\6&263fe3ae&0&0000` como “Dispositivo de juego compatible con HID”, estado Iniciado, driver `input.inf` y extensión `hidgamepad.inf`; también encontró la interfaz USB. La sonda `node scripts/probe-hid.js` terminó con código 1 (“No se encontró un control en modo Switch (057e:2009)”) y `node-hid` devolvió lista vacía para los dos VID/PID buscados. Esto verifica enumeración PnP, no eventos de botones; la diferencia entre PnP y `node-hid` queda sin resolver hasta repetir con el mando conectado y verificar informes.

Build Windows autorizado: se instaló CMake/CTest 4.4.4 desde WinGet y se extrajo el paquete oficial SDL2 2.32.10 VC x64 bajo `build/dependencies` (ruta ignorada por Git). Se instaló Visual Studio Build Tools 2026 18.12.1 con el workload C++ de escritorio y se aceptó su EULA para esta instalación. CMake configuró con generador Visual Studio 18 2026, MSVC 19.52.37029.0 y Windows SDK 10.0.26100.0. El primer build emitió C4267 por pasar el tamaño de `guid_` de `size_t` a `int`; se añadió conversión explícita del buffer fijo de 33 bytes. El build serial posterior terminó sin advertencias. CTest Debug pasó 6/6.

Pocket Lo-Fi `--anbernic-dev` en Windows abrió el 80NB por SDL como `CONNECTED / RAW ONLY`, con nombre “Dispositivo de juego compatible con HID” y GUID `03009C25C82D00001830000000007700`. SDL no lo mapea a GameController. En la sesión USB actual, tras varias pulsaciones y movimientos físicos, no aparecieron líneas `BUTTON` en stdout ni cambios en el campo `rawEvent` o los ejes mostrados en ventana; PnP continuó mostrando el HID en estado Iniciado. El usuario reporta que el detector existente ya había funcionado antes por USB en esta PC. Su Control Center actual identifica `2dc8:3018` como otro modo y su conexión solo admite `057e:2009`; la causa de la diferencia con la prueba previa queda abierta. No se verificó todavía recepción de entradas fuera de las apps. No fijar el mapeo.

Prueba de teclado físico en Pocket Lo-Fi Windows (2026-11-29): el usuario reportó haber completado las teclas y ejes disponibles; el registro SDL contiene transiciones de NORTH, WEST, SOUTH, EAST, L1, L2, R1, R2, cruceta, SELECT, START y MENU. La ventana mostró valores de eje durante la prueba. L3 y R3 quedaron pendientes: el diagnóstico no les asigna teclas. Esta prueba confirma el camino de teclado y no resuelve el ruido del 80NB en SDL.

Alcance acordado (2026-11-29): usar teclado durante el desarrollo desktop. El 80BitDo queda descartado como dispositivo de prueba. Probar controles físicos al trabajar con la consola RG35XX Pro. S0-05 y S0-06 están verificados en desktop; el siguiente incremento es S0-07, toolchain/sysroot de la consola.
S0-05 y S0-06 cerrados en Windows desktop (2026-11-29): tono y WAV audibles confirmados por el usuario; CTest Debug 7/7. El 30 de noviembre empezó DESK-01 para una primera superficie Perform antes del acceso a consola.

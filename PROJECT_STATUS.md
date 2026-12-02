# Estado de Pocket Lo-Fi

Actualizado el 2 de diciembre de 2026. Sprint activo: **Sprint 0 · Hardware Foundation**, con un prototipo desktop inicial de Perform. Versión actual: aplicación 0.9.0 (hitos 0.2 a 0.9 completos en escritorio), sin release. Versión objetivo: **1.0**, que se acepta en la RG35XX Pro con [ACCEPTANCE_1_0](docs/user-guide/ACCEPTANCE_1_0.md). Manual: [MANUAL](docs/user-guide/MANUAL.md).

**Ensayo automático (CON-06, 2026-12-02):**
- El port incluye «Pocket Lo-Fi Ensayo». Reproduce solo el beat SATIE (DEMO-03, v2 con las funciones de SMP-02) en unos 8 minutos y escribe `ensayos/FECHA-HORA/informe.txt`.
- El informe registra acciones, páginas, estados, carga del callback por segundo, frames, memoria y latencia de pulsación a audio.
- Probado en macOS y con el binario aarch64 en la VM; pendiente en la consola.
- `tools/analyze_report.py` analiza la carpeta del ensayo: veredicto frente a S0-08 y gráficas por segundo (CON-07).

**Design Kit v1 (KIT-01, 2026-12-02):** revisión documental en [DESIGN_KIT_V1](docs/research/DESIGN_KIT_V1.md). El repositorio prevalece; quedan seis pendientes, entre ellos alinear SYSTEM.md con el bloque de 128 frames y `retainedGenerations`.

**Samples de hasta 30 s (SMP-01, ADR-035 aprobada):** implementado y probado en escritorio y aarch64. Falta medir en la consola la memoria, la carga y el autoguardado con clips largos.

**Funciones de sampler de referencia (SMP-02, ADR-036 a ADR-039, aprobadas por delegación):** las once propuestas de [SAMPLERS_REFERENCIA](docs/research/SAMPLERS_REFERENCIA.md) están implementadas y probadas en escritorio y en la VM aarch64.
- PCM24, skip-back de 30 s del master y RECALL de golpes (ADR-036).
- ROLL 1/8, 1/16 y 1/32 sincronizado al reloj por frames (ADR-037).
- Chop con MODE (rejilla y HITS), KEYS (escalas en 16 pads) y TAG; aplanar pad; DJFX TAPE STOP, HALF TIME y RPT 1/4, 1/8, 1/16 (ADR-038).
- Ducking por sidechain en los buses (mixer v4), color de pad (kit v9) y monitor AUDIO LOAD / MEMORY en SYSTEM (ADR-039).
- Cambio de controles: con el mando, Select+Arriba/Abajo son ahora skip-back y ROLL; el banco sigue en Select+Izquierda/Derecha.
- Pendiente en la consola: RSS con el anillo de skip-back (≈ 11 MiB), coste de ROLL 1/32 en varios pads y escucha de half-time y tape stop.

## Alcance y motores

Sampler portátil nativo, offline y operado con controles físicos. El monolito modular separa el núcleo C++20 de SDL, almacenamiento y UI. Audio usa un reloj por frames, memoria preparada y comunicación SPSC. El worker atiende disco y decodificación; main publica comandos y audio mantiene su propio estado.

| Área | Estado |
|---|---|
| Hybrid Sampling | Especificado. Regiones no destructivas sobre WAV inmutables; perfiles por voz. Chop de escritorio asigna regiones (DESK-21), las guarda en el kit v2 (DESK-22) añade pitch ±24 por pad con varispeed Hermite y kit v3 (DESK-23), reverse y loop por pad con kit v4 (DESK-24), gate, choke, pánico y cola SPSC de comandos con kit v5 (DESK-25), y cortes equidistantes, zoom y undo en Chop (DESK-26). Perfiles de sonido CLEAN/VINTAGE/DIGITAL/ANALOG por pad con kit v8 (PR-01, ADR-032). PCM24, skip-back, auto-chop, escalas, aplanar pad y color de pad con kit v9 (SMP-02, ADR-036/038/039). |
| Hybrid Groove | Secuenciador de 16 pasos con BPM, swing, transporte y disparo exacto al frame (DESK-27), guardado con el kit según ADR-023, grabación en vivo con overdub y cuantización (DESK-28), patrones de 1–4 compases con velocity por paso (DESK-29), microtiming con NUDGE y grabación que lo conserva (DESK-30), y 16 patrones con cambio en el compás siguiente (DESK-31), según ADR-024. Cadena SONG con transiciones al frame (DESK-33) y guardada con el kit (DESK-36). Plantillas de swing en GROOVE (GR-01). ROLL y RECALL (SMP-02, ADR-036/037). |
| Hybrid FX | Especificado. DSP original con carácter lo-fi y controles de performance. FX-01 a FX-03 implementan la cadena master DELAY → VERB → VINYL → TAPE → WOW → CRACKLE/HISS → BITS/RATE → filtro resonante → gain → limitador a 0 dBFS, con la interfaz de DSP.md y la página FX editable (quince filas); se guardan con el kit según ADR-029 (FX-04). FX-05/06 añaden delay al BPM, isolator LR4, DJFX momentáneo y presets. Pendientes FX por bus y CPU medida en la consola. |
| Hybrid Mixer | Especificado. Canales de pad, dry/buses/master, captura y exportación. MX-01 implementa los canales por pad (volumen, pan, mute y solo con la política aprobada) y la página MIX; MX-02 los guarda con el kit (ADR-030) EX-01 exporta el beat a WAV desde Projects y ME-01 añade el medidor del master (pico y LUFS). BS-01, RS-01 y MT-02 completan buses A/B/C, resample a pad y medidores por pad (ADR-033). |
| Hybrid Storage | Kit generacional v1–v9 como proyecto de la 1.0 (ADR-034); paquetes `.plkit` portables, autoguardado y recuperación (PK-01, RC-01). Pendientes después de la 1.0: `project.json`, índice, tags y favoritos, y modo Linked. |
| Hybrid Modular Architecture | Especificada. Estado editable, runtime y visual separados. |
| Controles y UI | Ventana SDL2 lógica de 320 × 240 con grid pixel art y ocho temas en vivo. 64 pads en cuatro bancos con voces independientes, todas las páginas del Design Kit funcionales y accesibles con el mando (NV-01), incluidas GROOVE, SYSTEM, MIDI y POWER (GR-01, SY-01). Controles físicos de la RG35XX Pro pendientes de validar en la consola (S0-04). |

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

- [ADR-030](docs/decisions/ADR-030.md) fue aprobada e implementada en MX-02: los canales del mixer viajan con el kit (archivo `mixer`, kit v7, que admite también `fx`). El port reconstruido en CON-04 ya los admite.
- [ADR-029](docs/decisions/ADR-029.md) fue aprobada e implementada en FX-04: los FX del master viajan con el kit (archivo `fx`, kit v6). Los builds anteriores rechazan los kits guardados con FX; el port se reconstruyó con FX, mixer y exportación en CON-04 (2026-12-01) y sigue pendiente su primera prueba en la consola.
- [ADR-019](docs/decisions/ADR-019.md) fue aprobada (opción A) e implementada en DESK-22. Falta medir la durabilidad del kit v2 ante cortes de energía en el filesystem de la consola.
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

## DESK-02 y preparación de consola (2026-11-30)

- Mac mini arm64 con Apple Clang 21.0.0, CMake/CTest 4.5.1 y SDL2 2.32.10 compilado localmente en `build/dependencies`. Debug, Release y ASan/UBSan compilaron y pasaron 9/9 cada uno con `cmake --build --preset` y `ctest --preset`. El smoke de carga local aceptó PCM16 válido y devolvió código 1 con un archivo inexistente. El usuario confirmó reproducción audible con las teclas de Perform en la Mac mini.
- RG35XX Pro física, capturas del 29 de noviembre. MustardOS 2606.0 Andromeda, build `db2a3bd0`, Linux 4.9.170, arquitectura reportada `aarch64`, Cortex-A53 de cuatro núcleos, Mali-G31, pantalla 640 × 480 y 973.35 MB de RAM reportados. Pendientes ABI de userspace, intérprete ELF, libc, SDL2, audio y controles. [Índice oficial de MustardOS](https://muos.dev/installation/torrents).

### DESK-03

Cuatro pads con asignaciones WAV independientes al arranque. Cada clip es inmutable durante la vida del dispositivo. Los disparos pendientes se coalescen al último por bloque y los pads comparten una voz. Desarrollo y pruebas en la Mac hasta la beta de escritorio. Validación de hardware por la noche.

DESK-04 añade cuatro voces fijas para Perform y mantiene los clips inmutables. Pruebas deterministas de mezcla, retrigger, fin de clips, saturación y cero operaciones de heap durante render. `cmake --build --preset` y `ctest --preset` en Debug, Release y ASan/UBSan, con 9/9 en cada uno.

DESK-05 completado en macOS. Perform abre hasta 16 WAV y mezcla las voces aunque cambie el grupo visible. Debug, Release y ASan/UBSan pasaron 9/9 cada uno con `cmake --build --preset` y `ctest --preset`. Smoke Release con SDL dummy cargó el kit de 16 WAV en las ocho paletas. Se comprobó rechazo de A17 y WAV inexistente en A16. Pendiente prueba audible del banco completo.

DESK-06 redujo el bloque solicitado por Perform de 512 a 128 frames, con reintentos a 256 y 512 si falla la apertura. SDL nativo negoció 128 frames a 48 kHz en la Mac mini. Debug, Release y ASan/UBSan pasaron 9/9 cada uno con `cmake --build --preset` y `ctest --preset`. CTest con SDL dummy verifica 128 frames para Perform y 512 para el diagnóstico. Falta medir latencia física y margen de CPU bajo carga sostenida.

DESK-07 implementó guardado y apertura de kits locales de Perform con publicación por generaciones inmutables. Debug, Release y ASan/UBSan pasaron 9/9 cada uno con `cmake --build --preset` y `ctest --preset`. La prueba verifica preservación de bytes, rechazo al sobrescribir, ausencia de generación publicada tras un WAV inválido y detección de un sample faltante. Se exportó y reabrió el kit de 16 pads en Release con SDL dummy. Pendientes escucha de reapertura y pruebas de durabilidad física.

DESK-08 implementó la primera UI propia de Perform en SDL a 320 × 240. Las ondas se preparan una vez en main con clips inmutables. Pasaron 9/9 por preset Debug, Release y ASan/UBSan, con pruebas de picos PCM y selección por flechas sin trigger. El kit completo superó el smoke con las ocho paletas.

DESK-09 adoptó la geometría del mockup para cabecera, forma de onda, cuadrícula y pie. Se revisó el render SDL de 640 × 480 frente a la referencia del Design Kit. Debug, Release y ASan/UBSan pasaron 9/9 cada uno.

DESK-10 igualó la métrica, los tamaños, las líneas base y la cobertura de la tipografía del mockup. En regiones de marca, título, KICK, SNARE, HAT y PERF, la captura SDL difirió como máximo en 3 de 255 niveles por canal RGB. Debug, Release y ASan/UBSan pasaron 9/9 por preset, y las ocho paletas abrieron el kit en smoke.

DESK-11 rasterizó el atlas tipográfico de Perform directamente para 640 × 480. SDL nativo en macOS confirmó esa salida. Debug, Release y ASan/UBSan pasaron 9/9 cada uno. El smoke con las ocho paletas verificó la salida de 640 × 480 con escala lógica entera 2×.

DESK-12 maquetó las ocho pantallas principales. Pruebas de clic, atajos, vuelta circular y Esc. El smoke dibuja cada pantalla a 640 × 480 y verifica la pestaña activa. Debug, Release y ASan/UBSan pasaron 9/9 por preset y el kit pasó smoke en las ocho paletas. Pendiente navegación interactiva en la consola.

DESK-13 añadió ocho vistas secundarias, rutas contextuales y teclado virtual con borrador acotado y confirmación. Pruebas de navegación y borrador, más smoke de las 17 vistas a 640 × 480 en ocho paletas. Debug, Release y ASan/UBSan pasaron 9/9 por preset. Pendiente prueba de interacción en la RG35XX Pro.

DESK-14 a DESK-16 conectaron FILE y Projects con Perform y completaron 64 pads en cuatro bancos. Debug, Release y ASan/UBSan pasaron 9/9 cada uno. Se verificó con eventos SDL sintéticos en el loop de la ventana el rechazo de un WAV inválido, importación en B02, cambio de banco, drop en D16, nombre, guardado y apertura. Una segunda ejecución abrió la generación guardada y los WAV se compararon byte por byte. Pendientes la prueba audible agrupada y el presupuesto físico en RG35XX Pro.

DESK-17 conectó cruceta y botones de mando mapeado con FILE y Perform. Las pruebas cubren selección silenciosa, prioridad y liberación del acorde Select+L2, asignación y vuelta. Debug, Release y ASan/UBSan pasaron 9/9 por preset. Falta validar controles integrados y asignar un WAV en la consola.

DESK-18 añadió el selector dedicado SELECT WAV al flujo de Perform. Prueba automatizada con navegación, rechazo de WAV inválido, asignación y reapertura del kit. Debug, Release y ASan/UBSan pasaron 9/9 por preset.

DESK-19 centralizó datos de Perform y verificó rechazo de rutas fuera de biblioteca, carpetas hermanas y enlaces simbólicos externos. Debug, Release y ASan/UBSan pasaron 9/9 por preset. Se repitió guardado y reapertura del flujo SDL con una raíz explícita. La ruta física de instalación sigue pendiente.

DESK-20 corrige la lista en caché del selector WAV. El flujo SDL sintético detectó un WAV añadido tras el primer escaneo al reabrir el selector.

Prueba audible de bancos confirmada por el usuario en la Mac mini. A01 siguió sonando al cambiar a B y disparar un pad. La prueba automatizada final de persistencia tras reiniciar pasó en dos procesos, tanto con SDL dummy como con audio nativo en la Mac mini. Projects volvió a abrir el kit con A01, B02 y D16, conservó los nombres y restauró los WAV byte por byte. El segundo proceso solicitó reproducir A01 y B02 con audio a 48 kHz, estéreo float32, 128 frames. En la verificación final, `cmake --build --preset` y `ctest --preset` pasaron 9/9 en Debug, Release y ASan/UBSan. La prueba de persistencia usó datos descartables. Siguen pendientes la validación física y las mediciones sostenidas en la RG35XX Pro.

DESK-21 conectó Chop al motor en la Mac mini. Se marcan inicio y fin sobre la onda real, se preescucha la región y se asigna a otro pad. El destino comparte el asset del origen, sin copiar ni modificar el WAV. Debug, Release y ASan/UBSan pasaron 10/10 cada uno con `cmake --build --preset` y `ctest --preset`, incluida la nueva prueba `chop.editor`. Las pruebas cubren regiones inválidas, una región de un frame, clips de uno y cuatro frames, preescucha, retiro de vistas, cero operaciones de heap en render y rechazo del guardado. Dos mutaciones temporales del código (inicio de región y validación del fin) hicieron fallar las pruebas. Un flujo SDL guionizado en una copia descartable, con video y audio dummy, recorrió Perform → Chop → marcar → preescuchar → asignar A02 → Perform → guardar rechazado. También pasó con ASan/UBSan, sin informes, y las capturas a 640 × 480 coinciden con la composición del mockup Dusty Jazz. Faltan la escucha manual de la preescucha y del pad asignado, la aprobación de ADR-019 y la validación en la RG35XX Pro.

Pruebas adicionales de DESK-21 en la Mac. Se capturó la salida real de la app con el driver SDL `disk` (48 kHz, float32, estéreo, 128 frames) y un WAV de referencia de 48 kHz con valores pseudoaleatorios distintos de cero. Cada segmento coincidió muestra a muestra con la fuente a −6 dB:

- preescucha de 12 000 frames: fuente 12000–24000;
- preescucha detenida con B a los 3 456 frames;
- A02 asignado: misma región;
- A01 completo: 48 000 frames;
- A02 tras cambiar de banco: misma región.

No hubo NaN/Inf ni diferencias entre canales, y el pico fue 0,305. El kit siguió en 480 044 bytes tras asignar.

Un segundo guion cubrió estos casos:

- Chop sobre un pad sin WAV;
- salida con B;
- fin antes del inicio e inicio en el final del clip, ambos rechazados;
- recorte del cursor en un Kick de 7 717 frames;
- región de un frame asignada a A03;
- aviso REPLACES y cancelación;
- Esc mientras se elige el destino.

También se sustituyó el WAV de A01 desde SELECT WAV. A03 conservó su asset y su región.

Ambos guiones pasaron con y sin ASan/UBSan, sin informes, y no se creó ningún kit. Las pruebas detectaron dos detalles de UI, ya corregidos. Chop sobre un pad vacío mostraba la onda del clip de prueba y ahora la muestra vacía. Las posiciones con paso de un frame y las longitudes menores de 1 ms aparecían como 0.000S y ahora se indican en frames. Tras la corrección, Debug, Release y ASan/UBSan pasaron 10/10. El harness de eventos y captura vive en una copia descartable, fuera del repositorio. La escucha humana y el mando físico siguen pendientes.

DESK-22 implementó en la Mac el kit v2 aprobado en ADR-019. Projects, `--kit` y `--save-kit` guardan y reabren las regiones de Chop. Cada WAV se escribe una vez y los kits sin Chop mantienen el formato anterior.

Pruebas de CTest:

- guardado v2 exacto: `format`, `pads` y un solo `S01.wav` idéntico al original para tres pads;
- reapertura con asset compartido, regiones, onda y nombre;
- un kit clásico se sigue leyendo;
- un lector antiguo rechaza el kit v2;
- 21 entradas malformadas: versión futura, región vacía, invertida o fuera del WAV, orden y duplicados, IDs, ceros a la izquierda, límites, espacios, CRLF, muestra ausente o enlazada y archivo sobredimensionado.

Dos mutaciones temporales hicieron fallar las pruebas: quitar la comprobación del orden de pads y quitar la deduplicación de WAV.

Debug, Release y ASan/UBSan pasaron 10/10. En una copia descartable y con eventos SDL, un primer proceso cortó A02 y guardó el kit desde Projects; un segundo proceso lo abrió desde Projects. La salida capturada con `SDL_AUDIODRIVER=disk` coincidió muestra a muestra: A02 tocó la región 12000–24000 y A01 los 48 000 frames completos. Pasó también con ASan/UBSan, sin informes.

Por terminal:

- `--kit` con un kit v2 abrió;
- `--kit` + `--save-kit` produjo una copia idéntica;
- `--pad` sustituyó solo un pad;
- un kit v2 corrupto devolvió `Invalid region for A01` con código 1;
- los 9 kits clásicos de `userdata/desktop-test/kits` siguieron abriendo.

Pendiente: la escucha humana y la durabilidad en la RG35XX Pro.

DESK-23 añadió pitch por pad en la Mac, con kit v3 según [ADR-020](docs/decisions/ADR-020.md), aprobada. Rango ±24 semitonos. El varispeed usa posición en punto fijo 32.32 y Hermite de cuatro puntos acotado a la región. En Chop, L2/R2 (teclas 2/4) cambian el pitch. La preescucha y la asignación lo usan, y elegir el propio pad actualiza su región y su pitch.

Pruebas de CTest:

- tabla de pasos con ±12 y ±24 exactos;
- editor y entrada de Chop;
- seno con pitch a 0, +12, −12, +7 y −24, con duraciones exactas, error interior <5·10⁻⁵ y muestras enteras idénticas;
- centinelas que prueban que no se lee fuera de la región;
- preescucha con pitch y rechazo de pasos inválidos;
- retiro de la voz al cambiar el pitch;
- cero operaciones de heap;
- kit v3 exacto y reapertura;
- 9 entradas de pitch malformadas.

El sanitizer detectó un desbordamiento en el búfer de la nueva prueba, no en el motor; se corrigió. Tres mutaciones temporales hicieron fallar las pruebas: leer fuera de región, ignorar el paso y usar interpolación lineal. Debug, Release y ASan/UBSan pasaron 10/10.

En una copia descartable con eventos SDL y `SDL_AUDIODRIVER=disk`, un proceso creó A02 (+12) y A03 (−12), actualizó A01 a +7 y guardó desde Projects. El kit quedó con un solo WAV y las líneas v3 `+7`, `+12` y `−12`. Otro proceso lo reabrió. La salida coincidió con un modelo independiente en Python:

- +12: 6 000 frames idénticos;
- −12: 24 000 frames idénticos;
- +7: 8 010 frames con error máximo de 5·10⁻⁸.

Pasó también con ASan/UBSan, sin informes. Pendientes: la escucha humana, el coste de CPU de Hermite con 64 voces en la RG35XX Pro y los perfiles Eco/lineal.

DESK-24 añadió reverse y loop por pad en la Mac, con kit v4 según [ADR-021](docs/decisions/ADR-021.md), aprobada.

- **Motor:** la posición es relativa a la región y en orden de reproducción. En loop, los vecinos de Hermite dan la vuelta a la región; sin loop se acotan a ella. Un pad en loop se detiene con la segunda pulsación.
- **Chop:** arriba/abajo eligen STEP, PITCH, REV o LOOP, y L2/R2 cambian su valor. Por defecto está seleccionado PITCH, así que L2/R2 siguen cambiando el pitch.

Pruebas de CTest:

- orden exacto en reverse y en loop;
- conmutación del loop y retiro de la voz al cambiar el modo;
- loops más rápidos que su longitud y de un frame;
- costura continua con un periodo exacto de seno, con error menor de 5·10⁻⁵;
- centinelas fuera de región y cero operaciones de heap;
- kit v4 exacto, reapertura y 7 modos malformados;
- lista de parámetros.

La prueba de controles se actualizó porque arriba/abajo dejaron de cambiar el paso, un cambio aprobado. Tres mutaciones temporales hicieron fallar las pruebas: acotar la costura, ignorar reverse y quitar la conmutación del loop. Debug, Release y ASan/UBSan pasaron 10/10.

En el flujo SDL con `SDL_AUDIODRIVER=disk`, un proceso creó A02 (R), A03 (RL) y A04 (L) y guardó el kit: un solo WAV y líneas v4 `R`, `RL` y `L`. Otro proceso lo reabrió. Cada segmento coincidió muestra a muestra con la región en reverse o con su repetición periódica:

- preescucha en reverse de 12 000 frames;
- preescucha en loop de 2,7 vueltas, detenida con B;
- A03 en reverse + loop durante unas 3,2 vueltas, detenido con la segunda pulsación;
- A04 en loop de 1,6 vueltas.

Pasó también con ASan/UBSan, sin informes. Pendientes: la escucha humana, el modo gate (requiere enviar al audio el evento de soltar), el choke y el pánico global; los tres se resolvieron en DESK-25.

DESK-25 implementó [ADR-022](docs/decisions/ADR-022.md), aprobada, en la Mac:

- una cola SPSC acotada de `AudioCommand` en lugar de la máscara de disparos, con 64 entradas reservadas para releases y un respaldo atómico por pad, para que ningún release se pierda;
- gate con release ligado al identificador del trigger, también tras cambiar de banco;
- choke groups 1–16;
- fundido de 96 frames;
- pánico al mantener Start/Espacio 0,5 s;
- GATE y CHOKE en la lista de parámetros de Chop;
- kit v5.

Pruebas de CTest, con la nueva `core.audio_command`, 11 en total:

- cola con reserva y estrés con dos hilos y 200 000 comandos;
- gesto de mantener pulsado;
- gate, release por identificador, gate + loop, choke y pánico con fundidos exactos;
- límites reales de la cola de `AudioOutput` con el dispositivo en pausa: 192 triggers, rechazo, 64 releases en reserva y respaldo;
- identidad del pad al soltar tras cambiar de banco y `cancelHeld`;
- mapeo de Start;
- kit v5 y 9 entradas malformadas;
- cero operaciones de heap.

Una prueba falló al principio porque esperaba la suma de voces en otro orden de coma flotante. Se ajustó al orden real, que es determinista. Cuatro mutaciones temporales hicieron fallar las pruebas: release sin identificador, choke desactivado, triggers sin reserva y release sin respaldo. Debug, Release y ASan/UBSan pasaron 11/11.

En el flujo SDL con `SDL_AUDIODRIVER=disk`, un proceso creó A02 (gate) y A03/A04 (choke 1) y guardó el kit v5. Otro proceso lo reabrió y el audio coincidió con el modelo:

- A02, mantenido unos 100 ms, sonó exacto hasta el límite de bloque y terminó con el fundido de 96 frames;
- A04 ahogó a A03 con un fundido cruzado exacto y siguió exacto hasta su final;
- el pánico con Espacio mantenido detuvo A01 a mitad del clip con el mismo fundido.

Pasó también con ASan/UBSan, sin informes. En el harness hizo falta un evento neutro para simular el despertar de 16 ms del bucle mientras Start está mantenido. Pendientes: escucha humana, robo de voces, telemetría de la cola en pantalla, programar comandos en un frame concreto (`targetFrame`) cuando llegue el secuenciador y validar la capacidad de la cola en la RG35XX Pro.

DESK-26 completó el flujo de Chop que describen SAMPLER y el mockup:

- cortes equidistantes (SLICES 1–16) con líneas discontinuas;
- preescucha del corte bajo el cursor;
- asignación en bloque a pads consecutivos;
- zoom 1×–16× con la onda de la vista;
- undo/redo de 32 pasos con Select+Arriba/Abajo;
- el próximo marcador indicado en el pie.

No cambia el formato porque los cortes son regiones. Pruebas de CTest:

- límites exactos de los cortes, también con menos frames que cortes;
- encaje hasta D16;
- vista del zoom centrada y acotada a los bordes;
- undo/redo con historial de 32 pasos y redo vaciado por una edición nueva;
- atajos de entrada y clic dentro de la vista ampliada.

Dos mutaciones temporales hicieron fallar las pruebas: redo sin vaciar y vista sin acotar. Debug, Release y ASan/UBSan pasaron 11/11.

En el flujo SDL con `SDL_AUDIODRIVER=disk`, la preescucha sonó exactamente el último corte (frames 21000–24000). Se probaron undo y redo, el zoom 4× se dibujó con los límites correctos y A05–A08 recibieron los cuatro cortes. El kit v2 quedó con un solo WAV. Tras reabrirlo, los cuatro pads sonaron cada corte exacto de 3 000 frames. Pasó también con ASan/UBSan, sin informes.

### Prueba integral automatizada de DESK-21 a 26 (2026-11-30)

A petición del usuario, la prueba manual agrupada se ejecutó automáticamente. Se usó una copia descartable de la app con el mismo código, más inyección de eventos SDL. El audio se grabó con `SDL_AUDIODRIVER=disk` (48 kHz, float32, estéreo, 128 frames) y se usaron tres WAV de referencia a 48 kHz. En una sola sesión se recorrió la lista completa:

- región y cortes en A01, con preescucha de dos cortes, undo/redo, zoom 4× y cortes asignados a A05–A08;
- A09 +3 y A10 +7;
- preescucha en reverse y en loop, y A11 en loop;
- choke 1 en A02 y A03, y gate en A03;
- en Perform: choke, gate, conmutación del loop, melodía con pitch, los cuatro cortes y pánico con Espacio mantenido;
- guardado desde Projects.

El kit v5 quedó con 3 WAV únicos y 10 líneas de pad. Un segundo proceso lo abrió desde Projects y repitió la parte de Perform.

Un clasificador en Python comparó cada fragmento de audio con modelos independientes. Coincidieron los 48 fragmentos de las cuatro capturas, en Release y ASan/UBSan y antes y después de reabrir:

- cortes y región en reverse, exactos;
- loops periódicos exactos;
- pitch +3 (10 091 frames) y +7 (8 010 frames) iguales al modelo Hermite;
- choke con cruce de 96 frames y Hat completo;
- gate y pánico con fundido de 96 frames.

No hubo NaN/Inf, los canales fueron idénticos y no hubo informes de los sanitizers. Las capturas a 640 × 480 mostraron el zoom con los límites correctos y A03 con `GATE ON CHOKE 1`. Esta prueba no sustituye la escucha humana, ni la entrada física de teclado o mando, ni la validación en la RG35XX Pro.

## DESK-27 · Primer secuenciador (0.3 Groove Machine)

El patrón de 16 pasos, el reloj sin deriva dentro del callback, el disparo exacto dentro del bloque, la vista SEQ conectada, Start como play/stop y el archivo `pattern` de [ADR-023](docs/decisions/ADR-023.md), aprobada, se implementaron en la Mac.

Pruebas de CTest, con la nueva `core.sequencer`, 12 en total:

- una hora a 85 BPM con swing del 57 %: 30 600 golpes en su frame exacto, con cero de desviación;
- límites de bloque con cinco tamaños;
- swing del 50, 57 y 60 % frente a SEQUENCER (24,706 y 35,294 ms);
- cambios de tempo con re-anclaje, sin golpes perdidos ni repetidos;
- edición en reproducción, play/stop, eventos simultáneos y patrón vacío;
- disparo exacto al frame dentro de un bloque de 128 y cero operaciones de heap;
- transporte real con el driver dummy;
- ida y vuelta del archivo `pattern` y 20 entradas malformadas;
- entrada de SEQ y Start corto frente a largo.

Tres mutaciones temporales hicieron fallar las pruebas: deriva de una parte en 28,8 millones, swing con error y tempo sin re-anclar. Debug, Release y ASan/UBSan pasaron 12/12.

En el flujo SDL con `SDL_AUDIODRIVER=disk`, el patrón se construyó con las teclas en SEQ: A01 en los pasos 1, 5, 9 y 13, A02 en 3, 4, 7, 11 y 15, 120 BPM y swing del 57 %. Se reprodujo con Start corto y se guardó; un segundo proceso lo reabrió y lo reprodujo. Los 54 golpes de las cuatro capturas (Release y ASan, antes y después de reabrir) cayeron en su frame exacto con el contenido exacto, incluido el paso 4 con swing, desplazado 840 frames, y el paso al segundo compás. Sin informes de los sanitizers. Pendientes: escucha humana, controles físicos y consola.

## DESK-28 · Grabación en vivo con overdub y cuantización

REC con Select+Start, captura en el callback con una cola SPSC de retorno, cuantización parcial en main (Q 0–100 %), overdub sin duplicados en la pasada de grabación y cuadrícula que muestra y borra golpes fuera de grid. Sin cambio de formato: los ticks fuera de grid ya los admite ADR-023 y Q es un ajuste de sesión.

La prueba con audio capturado destapó dos fallos reales, ya corregidos:

- **Arranque con patrón anterior:** si se pulsaba play justo después de editar el BPM, el transporte arrancaba con el patrón anterior y se reanclaba al llegar el nuevo, desplazando la línea temporal 1 000 frames. Ahora el callback lee la orden de transporte antes que el patrón y main publica la última edición antes de dar play.
- **Golpe doble:** un golpe tocado antes del paso se cuantizaba hacia delante y el secuenciador lo repetía en la misma pasada. Ahora se omite ese pad durante medio paso.

Dos mutaciones temporales hicieron fallar las pruebas: cuantización sin porcentaje y grabación sin REC armado. Debug, Release y ASan/UBSan pasaron 12/12.

En el flujo SDL (A03 de referencia en el paso 1, 120 BPM, REC y cuatro golpes en vivo con A01/A02), cada golpe se guardó en la cuantización exacta de su frame. No hubo duplicados, y el compás siguiente y la reapertura sonaron en frames exactos, en Release y ASan. En el harness hubo que sustituir las esperas largas por esperas cortas con un evento neutro, que simulan el despertar de 16 ms del bucle real; con `SDL_Delay` largos el último golpe llegaba tarde a main.

Pendientes: medir y compensar la latencia de entrada, microtiming, varios compases y patrones, aplicar la velocity y escucha humana.

## DESK-29 · Compases y velocity

Patrones de 1–4 compases dentro del formato de ADR-023: L1/R1 navegan y BARS se edita en X EDIT, rechazando reducciones que eliminarían golpes. La velocity por paso escala la voz linealmente; 100 conserva el nivel anterior. L2/R2 la editan y la celda se llena según su valor.

La prueba nueva destapó que el lector del patrón limitaba los ticks a 4 dígitos, lo que rompía los patrones de 4 compases; ya está corregido. Dos expectativas anteriores rechazaban `bars 2` según el límite «1 por ahora»; se cambiaron a `bars 5`, que sigue fuera de rango, porque ADR-023 ya preveía 1–4.

Una mutación que ignoraba la velocity del secuenciador hizo fallar la prueba añadida. Debug, Release y ASan/UBSan pasaron 12/12. El flujo SDL con un patrón de 2 compases y velocity 50, 100 y 125 dio 30 golpes exactos en frame y amplitud, en Release y ASan, antes y después de reabrir.

Pendientes: microtiming y varios patrones (requieren ADR de formato), latencia de entrada y escucha humana.

## DESK-30 y DESK-31 · Microtiming y 16 patrones

[ADR-024](docs/decisions/ADR-024.md), aprobada. Cada golpe tiene un desplazamiento de −119 a +119 ticks, después del swing. NUDGE lo edita en X EDIT y la grabación con Q por debajo de 100 conserva parte de la distancia al paso con swing más cercano (`quantizeHit`). Un golpe adelantado del paso 1 suena antes del compás siguiente, también en la primera vuelta. PTN01–PTN16 tienen su propio BPM, swing y compases. El campo PTN elige el patrón; si suena otro, el callback lo retiene y cambia en la línea de compás con frame exacto. El formato es `pocket-lofi-pattern 2` solo cuando hay desplazamientos, y `pattern-02`…`pattern-16` solo cuando tienen golpes.

Las pruebas encontraron un fallo propio en el cambio de patrón. Si la línea de compás caía justo al final de un bloque de 128 frames, el cambio se saltaba ese compás y todos los alineados siguientes. Pasaba según dónde quedara el ancla tras un cambio de tempo: 8 de 30 corridas en Release y 5–6 de 15 en una traza aislada. Ahora ese compás cambia al terminar el bloque. Se añadieron pruebas deterministas en el núcleo y en `renderSequenced` (300 BPM, frame 38 400), y una mutación que restaura la condición anterior las hace fallar. Un primer arreglo que aceptaba el compás actual hacía que un cambio pedido en el frame 0 entrara al instante; la prueba existente lo detectó y se descartó sin tocar su expectativa. También se corrigió la cabecera de SEQ, que mostraba el tempo del patrón editado en lugar del que suena.

Las expectativas anteriores se cambiaron solo por contratos aprobados: el ciclo de X EDIT con NUDGE y PTN, y `quantizeTick` sustituido por `quantizeHit`.

Debug, Release y ASan/UBSan: 12/12, sin warnings. Release repetido: 0 fallos en 30 corridas de audio.tone y en 20 de audio.tone con core.sequencer; ASan/UBSan, 0 en 10. Traza aislada: 0 atascos en 45. El flujo SDL con audio capturado, en Release y ASan, usó PTN01 a 120 BPM con swing 60 % y NUDGE −5/+13, y PTN02 a 100 BPM. El cambio se pidió a mitad de compás, se grabó con Q 50 % y después se guardó y reabrió. Todas las capturas coinciden muestra a muestra con un modelo independiente: el cambio cae en +96 000 frames (y en +192 000 tras reabrir), y cada golpe grabado guarda el tick y el desplazamiento que predice el modelo. ASan/UBSan no informó de errores.

Pendientes: cadenas de patrones y canción, copiar/vaciar patrones, compensación de la latencia de entrada, escucha humana y prueba en consola.

## DESK-32 · Copiar y vaciar patrones

Implementado según ADR-025. Se añadieron pruebas para la edición y la persistencia con el formato vigente. Build, CTest y validación manual pendientes. DESK-33 se implementó según ADR-026.

## DESK-33 · Cadena temporal de patrones

Implementado según ADR-026 con snapshot acotado, transiciones al frame, transporte y editor SONG. El cálculo independiente en Python coincidió con la referencia racional en 110 fronteras a 110 BPM. `git diff --check` pasó. Build, CTest, escucha, coste del callback con patrones llenos y consola pendientes. Para DESK-34 se preparó el protocolo de medición en SEQUENCER.

## DESK-34 · Medición de latencia de entrada

El analizador local `tools/measure_latency.py` empareja contacto y salida en un WAV estéreo con reloj común y reporta latencia por pulsación, mediana, p95 y rango. `python3 -B -m unittest discover -s tools -p test_measure_latency.py` pasó 4/4. La prueba sintética recuperó retardos conocidos de 240 y 241 frames a 48 kHz. Pendientes: captura física y aislamiento del retraso de software antes de elegir una compensación de REC.

DESK-34 incorpora la sonda optativa `--latency-probe`. Se añadieron comprobaciones de acuses FIFO y rechazo en el test de audio. Build y CTest siguen pendientes, y el test Python del analizador volvió a pasar 4/4. Falta medir con dispositivo físico y confirmar la calibración antes de aplicar ADR-027.

## DESK-35 · Compensación de posición de REC

Motor implementado según ADR-027. El valor predeterminado sigue en cero. Una referencia independiente en Python coincidió con los 10 casos esperados de posición, tempo y fronteras. Las 4 pruebas Python del analizador pasaron y `git diff --check` pasó. Se añadieron pruebas de C++ del reloj y de identidad de patrón, pendientes de build y CTest. Falta medir y fijar el rango configurable. Se preparó ADR-028 para DESK-36.

## Corrección de build (2026-11-30)

`670f7f5` no compilaba por una línea residual en el callback del tono de diagnóstico. Tras eliminarla y actualizar dos pruebas desactualizadas (mensaje de uso con `--latency-probe` y ciclo de campos de SEQ con COPY y CLEAR), los tres presets de macOS arm64 compilan sin advertencias y pasan CTest 12/12, sin errores ASan/UBSan. DESK-32 a DESK-35 quedan con build y CTest verificados; escucha manual, mediciones de latencia y consola siguen pendientes.

## DESK-36 · Cadena de SONG en el kit

ADR-028 aprobada e implementada. La cadena se guarda en `song` dentro de la generación del kit y se restaura desde Projects y `--kit`; `--save-kit` la conserva al crear una variante. Debug, release y sanitizers pasan 12/12 sin advertencias; el flujo `--kit`/`--save-kit` se comprobó con el ejecutable. Pendiente: escucha manual del ciclo guardar, reiniciar, abrir y reproducir.

## QA-01 y DESK-37 · Pruebas E2E y cambio de patrón en vivo (2026-11-30)

El arnés `pocket-lofi-e2e` ejecuta la ventana real sin pantalla, con teclas inyectadas y audio grabado a disco. Resultados en macOS arm64 (Release):

- SEQ + SONG + Projects: kit `AA` con PTN01, PTN02 y `song` exactos. La cadena sonó al frame (negra = 33 881–33 882 frames a 85 BPM, compás 135 529) y, reabierta en otro proceso, con los mismos tiempos. Un kit sin cadena dejó SONG en silencio.
- SEQ: BPM 90, swing 56, 2 compases, velocity 110 (ganancia ×1,1 medida), NUDGE +6 (formato v2), COPY con reemplazo cancelado y CLEAR. Caja con swing y NUDGE a 9 159 frames del compás 2 (esperado 9 160).
- REC con Q 100 %: 5 pulsaciones dieron 5 golpes en la rejilla, sin duplicados en la segunda vuelta.
- Fuzz con ASan/UBSan: 3 × 1 200 teclas aleatorias en todas las pantallas, sin informes, NaN ni recortes; salida limpia.

El cambio en vivo de PTN fallaba (DESK-37) y se corrigió; una revisión independiente del protocolo no halló carreras y sus dos hallazgos (duplicado al reelegir el patrón en cola y un test sensible a la carrera) se corrigieron; el escenario E2E confirma que PTN03 ya no se cuela y que volver a PTN02 lo cancela. Debug, Release y sanitizers pasan 12/12 en tres ejecuciones cada uno.

Bloqueos para la consola: el firmware es muOS (indicado por el usuario), pero la versión de glibc y SDL2 del dispositivo está sin leer (S0-01) y ningún toolchain Linux ARM64 en el equipo (sin Docker ni cross-compiler). Instalar uno requiere autorización.

## CON-01 · Build para muOS y pruebas solo con mando (2026-11-30)

Design Kit v7 revisado: confirma muOS 2606.0 Andromeda y pide validar las rutas por mando, en particular reabrir kits desde Projects. Con un mando virtual SDL se completó el flujo solo con mando: pads, grupos con L2/R2 como ejes, Select+L2, SEQ, SONG, nombrar/guardar/reabrir en Projects y Menu (DESK-38, nuevo). La VM UTM del kit se sustituyó por OrbStack + Debian 11 arm64 (glibc 2.31) para compilar; no emula el H700.

Build aarch64 con GCC 10.2 y CMake 3.25: sin advertencias, CTest 12/12 y escenario SONG con tiempos idénticos a macOS. El binario requiere glibc ≥ 2.17 y `libSDL2-2.0.so.0` ≥ 2.0.14. `build/portmaster/pocketlofi.zip` se probó con un `control.txt` simulado (CFW muOS). Pendiente: primera ejecución en la RG35XX Pro, mapeo físico, audio real (bloque de 128 frames en H700) y S0-08.

## KIT-02 y DEMO-01 · Design Kit v7 y demos de beat (2026-11-30)

El Design Kit v7 se revisó entero (60 archivos, hashes del manifiesto correctos) y se documentó en `docs/research/DESIGN_KIT_V7.md`. Tres beats se hicieron solo con el mando virtual y se ejecutaron en vivo ante el usuario; el último, DUSTY, usa 16 sonidos CC0 de VCSL con una cadena lofi aplicada al preparar los samples (la app aún no tiene FX). El usuario lo aprobó. La misma sesión JAZZ en Linux arm64 produjo un kit idéntico al de macOS. Pendientes: FX en tiempo real (0.4), registros legales por WAV (LEGAL-01, pospuesto) y la prueba en consola.

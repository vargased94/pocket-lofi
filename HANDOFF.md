# Continuidad de desarrollo

## Último incremento

Corrección de build (2026-11-30) sobre `670f7f5`. El commit dejó `output->callbackFrame_` en el callback del tono de diagnóstico, donde `output` no existe, y el proyecto no compilaba. Se eliminó la línea; el contador de frames pertenece solo al callback de Perform. Se actualizaron `check_invalid_argument.cmake` (uso con `--latency-probe`) y `seqEditing()` en `perform_pad_input.cpp` (ciclo de X con COPY y CLEAR de DESK-32). En macOS arm64, `desktop-debug`, `desktop-release` y `desktop-sanitizers` compilan sin advertencias y CTest pasa 12/12 en cada preset, sin errores ASan/UBSan. El analizador Python pasa 4/4. Con esto, DESK-32 a DESK-35 quedan con build y CTest verificados; siguen pendientes la escucha manual, las mediciones de latencia, la aprobación de ADR-028 y la consola.

DESK-36 (2026-11-30) implementa [ADR-028](docs/decisions/ADR-028.md), aprobada por el usuario. `storage::parseSong`, `formatSong` y `loadKitSong` en `perform_kit.cpp` leen y escriben el archivo `song`. `savePerformAssets` recibe la cadena; Projects (`DesktopLibrary`), la ventana (`--kit`) y `--save-kit` la conservan. Abrir un kit sustituye `song.chain` por la del kit. Pruebas en `audio_tone.cpp`: ida y vuelta con orden, repetición y ranura vacía; 16 entradas; cadena vacía sin archivo; kits antiguos; rechazo de versión, tamaño, symlink y cadena inválida antes de crear el destino; parser estricto; reapertura en Projects; render de la cadena reabierta con las fronteras de ADR-026. Dos mutaciones del código (aceptar `PTN00` y no escribir `song`) hacen fallar el test. Tres presets 12/12 sin advertencias. CLI comprobada: `--kit a --save-kit b` copia la cadena y un `song` con `PTN17` impide crear el destino.

Prueba manual pendiente: en SONG crea PTN01, PTN02, PTN01 con golpes en dos patrones, guarda desde Projects con F1/F2, reinicia la app, abre el kit y pulsa Start en SONG. Debe sonar la misma cadena. Abre después un kit sin cadena y comprueba que SONG queda vacío.

QA-01 y DESK-37 (2026-11-30). El usuario pidió que las pruebas las haga el agente y que solo pruebe en la consola una versión estable. `pocket-lofi-e2e` (ver `tests/e2e/README.md`) ejecuta la ventana real sin pantalla con teclas inyectadas y audio a disco. Lanzar la app desde el shell en segundo plano la cierra al instante; usar el arnés o el panel de Terminal. Escenarios verificados: SONG guardado y reabierto, SEQ completo, REC y cambio de PTN en vivo; fuzz de 3 × 1 200 teclas con ASan/UBSan limpio. Se corrigió DESK-37 (tres ranuras de patrón, reclamo del cambio en el callback y cancelación); una revisión independiente del protocolo no encontró carreras ni errores de orden de memoria, y señaló dos fallos que se corrigieron: elegir de nuevo el patrón ya en cola (o recién entrado en la barra) encolaba un duplicado que lo reiniciaba, y el test de cancelación podía fallar si perdía la carrera con la barra. Siguiente: S0-01 y S0-07, que necesitan saber el firmware de la RG35XX Pro y autorización para instalar un toolchain Linux ARM64.

CON-01 (2026-11-30). Hay un port de PortMaster listo en `build/portmaster/pocketlofi.zip` (ver `packaging/portmaster/README.md`); el usuario lo probará en la RG35XX Pro con muOS. Entorno: OrbStack (instalado con autorización) y la máquina `plf-build` (Debian 11 arm64, SDL2 en `/opt/sdl2`). Se reconstruye con `orb -m plf-build -u root packaging/portmaster/build-port.sh`. Al recibir `ports/pocketlofi/log.txt` de la consola, registrar en S0-01 glibc, SDL, audio negociado y resolución. Riesgos abiertos: Perform pide bloques de 128 frames por defecto (en H700 puede haber crujidos; SYSTEM propone 512); CON-02 permite cambiarlo con `AUDIO_FRAMES` en el lanzador, mapeo físico de botones sin validar y ausencia de gptokeyb (sin hotkey de salida forzada).

KIT-02 y DEMO-01 (2026-11-30). Design Kit v7 analizado en `docs/research/DESIGN_KIT_V7.md` (el zip sigue fuera del repo). Demos de beat por mando en `docs/user-guide/BEAT_DEMOS.md`; herramientas en `tools/demo`. Los samples y kits de las demos viven en `userdata/` (ignorado). El usuario aprobó la demo DUSTY y autorizó commit y push. LEGAL-01 (registros por WAV) quedó pospuesto por decisión del usuario.

## Pruebas y pendientes

Debug, release y ASan/UBSan pasaron seis pruebas cada uno en macOS antes de los incrementos de audio. Pasó el smoke test del modo RG35XX Pro también con el backend nativo. En otra ejecución nativa SDL detectó un Nintendo Switch Pro Controller, sin confirmar identidad ni pulsaciones físicas. Se verificaron teclado simulado y joystick virtual SDL en macOS arm64, incluidos ejes, zona muerta, posiciones, Start/Select, cuatro hombros, pulsaciones simultáneas, duración y desconexión. Ningún GUID ni índice físico del 80NB se fijó a partir de la simulación. S0-04 queda para validar los controles integrados de RG35XX Pro; el 80BitDo se descartó. S0-05 y S0-06 ya avanzaron en Windows desktop.

En una prueba física en macOS, SDL anunció repetidamente el mismo mando sin registrar pulsaciones del joystick. El diagnóstico permite ahora eventos del mando sin foco y registra desconexiones. La prueba sin el driver HIDAPI de Switch no enumeró el mando. Pendiente repetir con conexión Bluetooth estable o USB y confirmar eventos físicos.

Se añadió persistencia local de la posición de la ventana y una indicación en pantalla para probar teclado o mando. Debug, release y ASan/UBSan pasaron las seis pruebas. Sigue pendiente verificar eventos físicos con el mando conectado.

En macOS por USB, IOKit reconoce el 80NB como 8BitDo Ultimate C. SDL enumeró el dispositivo como joystick crudo y recibió un evento de hat con `SDL_JOYSTICK_HIDAPI=0 SDL_JOYSTICK_MFI=0`. En la prueba con los drivers predeterminados SDL enumeró cero dispositivos. El mapeo físico sigue pendiente.

Una captura USB con IOHID acotada al 8BitDo y sondeo explícito de SDL encontró el dispositivo (6 ejes, 15 botones y 1 hat), pero no registró cambios de botones ni ejes durante la captura. El valor inicial del hat no confirma una pulsación. El teclado se confirmó por prueba directa del usuario. Queda pendiente comparar con una sesión Bluetooth sin cable.

Investigación USB del 80NB: el dispositivo físico enumeró como `2dc8:3018`. Forzar temporalmente `SDL_GAMECONTROLLERTYPE=0x2dc8/0x3018=SwitchPro` hizo visible un joystick en el conteo de SDL 2.32.10, pero desapareció antes de que SDL pudiera abrirlo. El modo IOKit lo enumera sin eventos físicos verificados. Pendiente probar por Bluetooth con el driver normal y el cable desconectado. [Manual del 80NB](https://download.8bitdo.com/Manual/Controller/Ultimate/Ultimate-C-Bluetooth-Controller.pdf) · [Driver SDL2](https://github.com/libsdl-org/SDL/blob/release-2.32.10/src/joystick/hidapi/SDL_hidapi_switch.c)

Prueba física por Bluetooth: macOS registró 8BitDo UM C NS (2dc8:3018). SDL lo abrió como joystick crudo por IOKit (6 ejes, 16 botones, 1 hat). El usuario confirmó varios intentos de pulsación. No se observaron transiciones de botones ni ejes en el registro de Pocket Lo-Fi ni en la captura IOHID/SDL. El backend predeterminado enumeró cero joysticks y el driver Switch Pro forzado perdió el dispositivo antes de abrirlo.

Prueba nativa de macOS sin SDL: IOHID abrió un dispositivo Bluetooth para el VID/PID del 80NB. GameController no enumeró ningún mando y, durante una captura de 45 segundos, IOHID recibió cero informes y GameController cero callbacks. No se modificó el firmware. Queda pendiente comprobar el mando en una plataforma oficialmente compatible o repetir con un emparejamiento Bluetooth nuevo.

USB directo sin Bluetooth: HIDAPI abrió una sola interfaz del 80NB (2dc8:3018, uso 1/5). La escritura de 64 bytes del comando de estado Switch `80 01` devolvió 64, sin respuesta del mando. La sonda detuvo la inicialización y leyó durante 35 segundos, con cero informes. El descriptor USB del dispositivo declara 0x01/0x02 como entradas y 0x01/0x81 como salidas. El protocolo de activación de este modelo sigue sin verificar. No se modificó el firmware.

Primera inspección en Windows: el Control Center existente mostró `8BitDo Ultimate C 2dc8:3018` como dispositivo en modo no compatible; no mostró un mando conectado porque su driver exige VID/PID Switch `057e:2009`. `pnputil /enum-devices /connected` encontró `HID\VID_2DC8&PID_3018\6&263fe3ae&0&0000` como dispositivo de juego compatible con HID, estado Iniciado, driver `input.inf` y extensión `hidgamepad.inf`, además de la interfaz USB. La sonda `node scripts/probe-hid.js` terminó con código 1 al no encontrar modo Switch (`057e:2009`); `node-hid` también devolvió lista vacía para esos VID/PID. PnP confirma que Windows enumera el dispositivo, pero no prueba eventos de botones. Falta repetir con USB y Bluetooth desconectado confirmados, comprobar pulsaciones fuera de Pocket Lo-Fi y esclarecer la discrepancia con `node-hid`.

Build Windows autorizado y verificado: CMake/CTest 4.4.4, Visual Studio Build Tools 2026 18.12.1, MSVC 19.52.37029.0, Windows SDK 10.0.26100.0 y SDL2 2.32.10 VC x64. Build de Pocket Lo-Fi y pruebas: `cmake --build build/windows --config Debug --parallel 1` y `ctest --test-dir build/windows -C Debug --output-on-failure`; seis de seis pruebas pasaron. Para ejecutar, se añadió el directorio `lib/x64` de SDL2 al PATH del proceso. El preset `desktop-*` sigue siendo Unix Makefiles; conservar el generador Visual Studio en `build/windows`.

CMake configuró con `-G "Visual Studio 18 2026" -A x64` y `SDL2_DIR` en `build/dependencies/SDL2-VC/SDL2-2.32.10/cmake`. Un primer build con paralelismo sin límite no mostró progreso visible y se interrumpió; el build serial pasó limpio tras hacer explícita la conversión de longitud del GUID a `int`.

Pocket Lo-Fi `--anbernic-dev` abrió el mando como `CONNECTED / RAW ONLY`; SDL informa `Dispositivo de juego compatible con HID`, GUID `03009C25C82D00001830000000007700`, sin mapeo GameController. En la sesión USB actual, tras varias pulsaciones y movimientos reportados por el usuario, no aparecieron líneas `BUTTON` en stdout ni cambios del campo `rawEvent`/ejes en ventana; PnP seguía indicando el dispositivo Iniciado. El usuario reporta que el detector existente sí había funcionado antes por USB en esta PC. El Control Center actual detecta `2dc8:3018` como otro modo, pero su implementación solo conecta `057e:2009`; la diferencia con la prueba anterior no está resuelta. No se comprobó entrada fuera de las apps. Mantener USB y no fijar mapping hasta reproducir y verificar posiciones.

El contenido completo de `Pocket-LoFi-Design-Kit-v1.zip` quedó extraído en `Pocket-LoFi-Design-Kit-v1/` (593 archivos). Después de cerrar S0-04, revisar e integrar su información útil al proyecto por partes, comparándola con los contratos actuales. No sobrescribir la documentación vigente con `legacy/` ni tratar mockups o fixtures como implementación verificada.

## Retomar en Windows

Clonar `https://github.com/vargased94/pocket-lofi.git` y trabajar desde `main`. Los presets `desktop-*` usan Unix Makefiles. Para un primer build en Windows con Visual Studio y CMake, usar un directorio de build nuevo y pasar `SDL2_DIR` si CMake no encuentra el paquete SDL2 2.32.10. El paquete debe corresponder a la arquitectura seleccionada.

```powershell
cmake -S . -B build/windows
cmake --build build/windows --config Debug
ctest --test-dir build/windows -C Debug --output-on-failure
.\build\windows\Debug\pocket-lofi.exe --anbernic-dev
```

Si se enlaza SDL2 dinámicamente, asegurar que la DLL esté junto al ejecutable o en PATH. Compilación Debug de Windows y CTest 7/7 verificados. S0-04 queda en espera de los controles integrados de RG35XX Pro; el usuario descartó el 80BitDo y no se debe reabrir su diagnóstico.

### Resultado USB más reciente (2026-11-29)

Steam quedó completamente cerrado. El mando permaneció por USB, sin Bluetooth, en modo Switch Pro (057e:2009, HID iniciado). El Control Center registró 0/18 botones en reposo, una pulsación de +, −, L, R, ZL, ZR cada uno y los cuatro extremos de ambos sticks; ambos regresaron al centro. El panel joy.cpl no abrió una ventana. Pocket Lo-Fi SDL predeterminado mostró CONNECTED / RAW ONLY, GUID 03009C257E0500000920000000007700, varios botones raw en estado sostenido y transiciones repetidas aunque los ejes estaban centrados. Desactivar SDL_JOYSTICK_WGI solo para el proceso dejó Pocket Lo-Fi sin dispositivo, incluso con HIDAPI Switch habilitado y RawInput sin desactivar. Eso apunta a WGI como la ruta usada por la configuración predeterminada, pero no identifica la fuente de los estados espurios. No cambiar firmware ni fijar mapping.

La pulsación aislada de + en Pocket Lo-Fi SDL predeterminado produjo el mismo resultado aparente que el reposo, según el usuario; no separó la entrada del ruido. No volver a pedir esa misma prueba. El usuario descartó el 80BitDo; no continuar ese diagnóstico. Build/CTest no se repitieron porque no hubo cambios de código.

Prueba de teclado físico en Pocket Lo-Fi Windows (2026-11-29): el usuario reportó haber completado las teclas y ejes disponibles; el registro SDL contiene transiciones de NORTH, WEST, SOUTH, EAST, L1, L2, R1, R2, cruceta, SELECT, START y MENU. La ventana mostró valores de eje durante la prueba. L3 y R3 quedaron pendientes: el diagnóstico no les asigna teclas. Esta prueba confirma el camino de teclado y no resuelve el ruido del 80NB en SDL.

### Enfoque acordado (2026-11-29)

No probar ni investigar el 80BitDo. El teclado físico está confirmado para el trabajo desktop; el usuario completó las teclas y ejes disponibles, salvo L3/R3, que no tienen asignación de teclado. Mantener S0-04 en espera de validación física con los controles de la consola RG35XX Pro. El trabajo de audio desktop no depende del mando.
### S0-05 — salida SDL2 (2026-11-29)

Implementado en Windows desktop. P reproduce un tono estéreo de 440 Hz, −24 dBFS, 1 segundo, fade in/out de 10 ms. El estado visible reporta formato SDL negociado; en esta máquina fue 48000 Hz, F32, 2 canales, 512 frames. El usuario confirmó que el tono se oye. El callback usa una petición atómica lock-free (varias pulsaciones pendientes se coalescen), no asigna ni destruye memoria y procesa float estéreo; el cierre pausa y cierra el dispositivo antes de destruir el generador.

Pruebas: cmake --build build/windows --config Debug --parallel 1 y CTest Debug 7/7 aprobados. Para CTest, añadir build/dependencies/SDL2-VC/SDL2-2.32.10/lib/x64 al PATH del proceso; sin esa DLL las pruebas de ejecutables fallan al arrancar. La prueba audio.tone usa SDL_AUDIODRIVER=dummy. La salida física de la RG35XX Pro sigue pendiente.

### S0-06 — clip WAV (2026-11-29)

Implementado y verificado en Windows desktop. V reproduce un WAV PCM16 sintético de 330 Hz, aproximadamente −24 dBFS y 250 ms. Se valida el tamaño RIFF y los límites de chunks antes de SDL; se carga y convierte a float32 estéreo antes del callback. El clip permanece inmutable mientras vive el dispositivo. El usuario confirmó que lo escucha; la ventana muestra `V:WAV READY`. CTest Debug pasa 7/7: WAV válido, truncado, IEEE float no admitido, salida finita/estéreo, silencio final y cero operaciones de heap durante render. La salida física en RG35XX Pro queda pendiente.

S0-07 (firmware, ABI, libc y SDL2 de RG35XX Pro) sigue pendiente de consola. En desktop, continuar con DESK-02: cargar un WAV local en un pad, validarlo y prepararlo fuera del callback.

### DESK-01 — primera pantalla Perform (2026-11-30)

Se añadió `--perform-dev`: pantalla pixel art con pads A01–A04; J/I/K/L los disparan como Y/X/B/A, sin interferir con el diagnóstico. Los pads comparten el clip sintético y una sola voz, y la UI lo indica. CTest de mapping y smoke UI incluido. Próximo incremento desktop: cargar un WAV local en un pad fuera del callback; no prometer todavía bancos, voces independientes ni guardado.

### DESK-02 y consola (2026-11-30)

En la Mac mini, `./build/desktop-release/pocket-lofi --perform-dev --wav build/perform-a01.wav` carga el WAV de prueba local en A01. A02–A04 conservan el clip sintético; los cuatro usan una voz. Los presets de este workspace tienen configurado el SDL2 exacto en la caché de CMake. Pasaron 9/9 pruebas en cada preset y el smoke con y sin archivo válido. El usuario confirmó reproducción audible al pulsar las teclas de Perform en la Mac mini el 30 de noviembre.

Las capturas de la consola confirman MustardOS 2606.0 Andromeda, build `db2a3bd0`, Linux 4.9.170, `aarch64` y pantalla 640 × 480. Para S0-01 y S0-07 falta extraer o inspeccionar el userspace de esa versión. Si hay terminal o SSH en la consola, recoger primero esta información de solo lectura:

```sh
uname -m
command -v getconf >/dev/null && getconf LONG_BIT
command -v getconf >/dev/null && getconf GNU_LIBC_VERSION
ls -l /lib/ld* /lib64/ld* /lib/libc.so* /usr/lib/libSDL2* /lib/libSDL2* 2>/dev/null
ls /dev/dri /dev/input /dev/snd 2>/dev/null
```

Registrar después la clase, máquina e intérprete ELF de un ejecutable del firmware y los símbolos requeridos por el build ARM. El frontend oficial usa una cadena `aarch64-buildroot-linux-gnu` para Cortex-A53. Falta conseguir un sysroot compatible y verificar SDL2 contra él. El ejecutable generado en la Mac es Mach-O; aún no hay paquete para consola. [Frontend de MustardOS](https://github.com/MustardOS/frontend/blob/main/README.md).

### Prioridad de trabajo

Desarrollo y verificación de la beta local en la Mac. La RG35XX Pro queda para la sesión nocturna. DESK-03 permite repetir `--pad A01 FILE` a `--pad A04 FILE` al abrir Perform. Se mantiene una voz y las asignaciones duran la sesión. El siguiente incremento de escritorio es añadir voces independientes para que los clips puedan solaparse.

DESK-04 completado en macOS. Perform reproduce hasta cuatro one-shots simultáneos. Verificar en una sola sesión J/I/K/L, disparos dobles y repetición de un pad mientras otro suena. Debug, Release y ASan/UBSan pasaron 9/9 por preset. Pendiente escuchar la mezcla de la nueva versión.

### DESK-05

El usuario confirmó la versión de cuatro voces y pidió agrupar las pruebas manuales. Se añadió el banco A de 16 pads, grupos por tap/hold, selector de tema al iniciar y salida con Esc. El kit sintético local está en `build/perform-kit` y cubre percusión, bajos, acordes y texturas. Prueba manual conjunta pendiente para el banco completo.

El usuario confirmó el banco de 16 pads y reportó retardo percibido. Perform abre ahora con un bloque menor. En la Mac mini, SDL negoció 48 kHz, float32, estéreo y 128 frames con el kit completo. La evaluación audible del cambio queda para la siguiente prueba conjunta.

### DESK-07

El usuario confirmó la mejora de respuesta con el bloque de 128 frames. Pidió cerrar cada instancia de prueba al confirmar su funcionamiento, antes de abrir una siguiente. En la comprobación de procesos de la Mac no aparecieron instancias activas de Pocket Lo-Fi.

Guardar con `--perform-dev --pad A01 archivo.wav --save-kit DIR` y reabrir con `--perform-dev --kit DIR`. El kit de 16 pads guardado en `build/dusty-perform-kit` pasó la comprobación de arranque con audio y video dummy. Se verificó que la copia de A16 coincide byte por byte con el original. La comprobación audible de reapertura se reserva para el siguiente bloque manual.

### DESK-08

Perform tiene una primera interfaz basada en el Design Kit. Muestra los 16 pads, el grupo activo y la forma de onda real del seleccionado. Las flechas izquierda y derecha cambian la selección sin reproducir. La prueba manual conjunta incluye el kit reabierto y estas interacciones.

DESK-09 aproxima Perform al mockup Dusty Jazz. La captura del render SDL con los WAV de prueba está en `build/perform-preview/perform.png`. La cabecera usa datos reales de audio y grupo; las pestañas futuras aparecen atenuadas.

DESK-10 identificó la rasterización de DejaVu Sans Mono 2.37 del mockup. Perform usa su atlas local en tamaños 6–10 px, con soporte de medio píxel para centrado. La captura actualizada está en `build/perform-preview/perform.png`.

DESK-11 mantiene la geometría lógica de Perform y renderiza su tipografía en la salida física de 640 × 480. La ventana nativa de la Mac confirmó `PERFORM VIDEO 640 x 480`. Queda pendiente comparar en la pantalla física de la consola.

DESK-12 añade navegación entre Perform, Chop, Seq, FX, Mix, File, Projects y Settings. Se entra con clic, Tab/Shift+Tab o acordes Shift. Solo Perform tiene motor conectado. Chop reutiliza la onda del pad seleccionado. La lámina de capturas SDL está en `build/perform-preview/workspace.png`.

DESK-13 completa las 16 vistas del kit y el teclado virtual. Mockups editables en `design/mockups/`, con 128 SVG copiados byte por byte de las ocho paletas y una propuesta de teclado. Motores de vistas secundarias pendientes. Referencia visual renderizada en `build/perform-preview/secondary-screens.png`.

### DESK-14 a DESK-16 · flujo de escritorio

Seleccionar pad en Perform, abrir FILE, elegir WAV, tocar y cambiar de banco. En Projects, F1 abre el teclado virtual, Enter confirma el nombre y F2 guarda. Volver a abrir desde la lista y comprobar que se restauran nombres y sonidos. El usuario hará una sola prueba manual del bloque. Las generaciones anteriores de 16 pads se siguen leyendo desde el arranque.

DESK-17 conecta Select+L2 con la asignación WAV al pad seleccionado. En la Mac se prueba con Shift+2, flechas, Enter y K. La compilación usa las posiciones normalizadas SDL para el mando; su equivalencia física queda pendiente en la RG35XX Pro.

DESK-18 cambia la entrada rápida desde Perform a SELECT WAV, con el pad de destino fijado, confirmación por Enter/A y regreso a Perform. La pestaña FILE sigue disponible. Se repitió la prueba sintética de importación y reapertura desde el atajo.

DESK-19 añade `--data-root`, inicia SELECT WAV y FILE en `samples/` y guarda en `kits/`. La Mac de prueba usa `userdata/desktop-test` con 16 WAV. El lanzador RG35XX Pro debe proporcionar la raíz de la tarjeta después de validar montaje.

DESK-20 refresca la lista al volver a abrir SELECT WAV. Para la prueba manual de bancos, `userdata/desktop-test/samples/BANK SWITCH 6S.wav` dura seis segundos. La ventana ya abierta se conserva para proteger sus asignaciones.

Prueba manual en la Mac mini confirmada por el usuario el 30 de noviembre. El WAV sintético de seis segundos en A01 siguió sonando al cambiar al banco B y disparar otro pad. La persistencia quedó verificada el mismo día con eventos SDL automatizados en dos procesos y una carpeta descartable. El primero importó B02 y D16, nombró el kit en el teclado virtual y lo guardó desde Projects junto con A01. El segundo arrancó sin WAV asignados, abrió el kit desde Projects, confirmó los tres nombres y solicitó reproducir A01 y B02. Los tres WAV guardados conservaron los bytes originales. Pasó con SDL dummy y con el backend nativo macOS a 48 kHz, estéreo, float32 y 128 frames. Queda pendiente el gate físico de la RG35XX Pro.

### DESK-21 · Chop conectado (2026-11-30)

- Núcleo sin SDL: `src/core/sample_region.hpp` define `[start, end)` en frames de fuente y su conversión a frames de salida. `src/core/chop_editor.hpp` contiene cursor, pasos, marcadores y destino.
- Entrada: `src/ui/chop_input.hpp` traduce teclado, clic y roles del mando. Con mando, B se queda en Chop para detener o cancelar (`workspace_controller.hpp`). Los controles están en README e INPUT_UI.
- Audio: `KitPad` reúne asset compartido, región y onda de la región. `PadView` da al callback clip, inicio y fin. La preescucha usa una voz propia y una petición atómica de 64 bits. `kitBytes` cuenta cada asset una vez.
- Guardado: DESK-22 implementa el kit v2 de [ADR-019](docs/decisions/ADR-019.md), aprobado en la opción A. `wholeClipKit` decide el formato: los kits sin Chop siguen en el original. `loadKitLayout` y `prepareKitLayout` leen ambos formatos para Projects, `--kit` y `--save-kit`.
- Verificación: Debug, Release y ASan/UBSan pasaron 10/10. Los flujos SDL guionizados se ejecutaron en una copia descartable, fuera del repositorio, también con sanitizers. La salida capturada con `SDL_AUDIODRIVER=disk` coincidió muestra a muestra con la región, la preescucha detenida y el pad completo. Los casos límite se detallan en PROJECT_STATUS. Se corrigieron la onda de Chop sin WAV y la visualización en frames para pasos de un frame y regiones menores de 1 ms. No se probó la escucha humana ni la consola.

Prueba manual agrupada en la Mac (Dusty Jazz, `userdata/desktop-test`):

1. En Perform, toca A01 (J) y abre Chop con Shift+I.
2. Mueve el cursor con las flechas y marca con I el inicio y el fin. Preescucha con L: debe sonar solo la región. K detiene.
3. Pulsa J, elige A02 con las flechas y confirma con L. Vuelve con Shift+J y toca A02 (I): debe sonar la región. A01 sigue completo.
4. En Projects, F1 para nombrar y F2 para guardar. Cierra la app, vuelve a abrirla y abre el kit desde Projects: A02 debe sonar como la región.

### DESK-23 · Pitch por pad (2026-11-30)

- `src/core/pitch.hpp`: rango ±24 y tabla en punto fijo 32.32. `PadView.step` lleva el paso al callback. Las voces y la preescucha avanzan en punto fijo con Hermite acotado a `[start, end)`. Pitch 0 copia muestras exactas.
- `KitPad.pitch` se guarda en el kit v3 de [ADR-020](docs/decisions/ADR-020.md), aprobada. El guardado elige el formato mínimo: clásico, v2 o v3.
- Chop: 2/4 (L2/R2) cambian el pitch. Al asignar, el destino puede ser el propio pad (`UPDATE A01 REGION AND PITCH`).
- Prueba manual: corta una región, asígnala a A02 con +12 y a A03 con −12, y toca ambos pads. Guarda el kit, reábrelo y repite.
- Pendiente: medir CPU con 64 voces en la RG35XX Pro y decidir el perfil Eco con interpolación lineal.

### DESK-24 · Reverse y loop (2026-11-30)

- `PadView` lleva `reverse` y `loop`. La voz avanza en orden de reproducción relativo a la región. En loop, la posición vuelve al inicio con su fracción y los vecinos de Hermite dan la vuelta a la región.
- Un trigger sobre un pad en loop que ya suena lo detiene (`PadVoices::voiceActive`).
- La palabra de preescucha empaqueta la longitud menos uno y los dos modos.
- `ChopParam` (STEP, PITCH, REV, LOOP): arriba/abajo eligen el parámetro y L2/R2 (2/4) cambian su valor.
- Kit v4 de [ADR-021](docs/decisions/ADR-021.md), aprobada, con un sexto campo `-`/`R`/`L`/`RL`. El guardado elige el formato mínimo.
- Prueba manual: en Chop, baja a REV o LOOP, actívalo con 4 y preescucha con L (K detiene el loop). Asigna la región a varios pads, tócalos en Perform y vuelve a pulsar un pad en loop para pararlo. Después guarda y reabre el kit.
- Pendiente: el modo gate, que requiere enviar al audio el evento de soltar, el choke y el pánico global. Se implementaron en DESK-25.

### DESK-25 · Gate, choke y pánico (2026-11-30)

- `src/core/audio_command.hpp` contiene `SpscQueue`, `AudioCommand` y `HoldGesture`.
- `AudioOutput::triggerPad` devuelve el identificador del trigger, o 0 si se rechaza. `releasePad` nunca pierde un release: si no cabe en la cola, usa el respaldo. `panic()` dispara el fundido general. Los contadores son `rejectedTriggers` y `fallbackReleases`.
- `PadVoices` tiene `trigger`, `release` y `panic`. Todos los fundidos duran `releaseFadeFrames` (96 frames).
- `PerformPadInput::takeReleases` informa del pad original de cada suelta. La ventana guarda el identificador de cada pad mantenido y vacía los releases en cada iteración.
- Start se traduce a Espacio; `startHold` despierta el bucle cada 16 ms mientras está mantenido.
- Chop tiene GATE y CHOKE (0–16). Kit v5 de [ADR-022](docs/decisions/ADR-022.md), aprobada.
- Prueba manual:
  - Pon GATE en un pad y mantenlo: debe sonar solo mientras está pulsado, también si cambias de banco.
  - Pon dos pads en CHOKE 1 y tócalos seguidos: el segundo corta al primero.
  - Mantén Espacio 0,5 s con varios pads sonando: todo se apaga.
  - Guarda el kit, reábrelo y repite.

### DESK-26 · Cortes, zoom y undo (2026-11-30)

- `ChopEditor` añade `slices`, `slice(i)`, `sliceAt`, `targetsFit`, el zoom con `viewStart`/`viewLength` y el historial `undo`/`redo` (`Snapshot`, 32 pasos).
- `chop_input.hpp` atiende Select+Arriba/Abajo y convierte los clics según la vista ampliada.
- La ventana dibuja los límites de cada corte y la onda de la vista, asigna los cortes en bloque y preescucha el corte bajo el cursor.
- Sin cambio de formato: los cortes se guardan como regiones v2/v3/v4/v5 según sus parámetros.
- La prueba manual agrupada de DESK-21 a 26 se automatizó a petición del usuario; los resultados están en PROJECT_STATUS.

### DESK-27 · Secuenciador (2026-11-30)

- `src/core/sequencer.hpp` contiene `Pattern`, `swungTime` y `SequencerClock`, sin SDL. `renderSequenced` en `wav_clip` dispara golpes exactos dentro del bloque.
- `AudioOutput` tiene `submitPattern` (dos ranuras), `play`/`stopTransport`, y `playing`/`playStep` publicados por el callback.
- `src/ui/seq_input.hpp` atiende la entrada de SEQ. La ventana mantiene la copia de edición, reintenta la publicación si hay una pendiente, redibuja el cabezal y trata Start corto como play/stop.
- El archivo `pattern` del kit sigue [ADR-023](docs/decisions/ADR-023.md). Projects, `--kit` y `--save-kit` lo conservan.
- Prueba manual: en SEQ (Shift+K) pon pasos con L, sube el BPM con I y flechas, reproduce con Espacio corto, guarda, reabre y reproduce de nuevo.
- Siguiente en 0.3: grabación en vivo/overdub con cuantización (hecho en DESK-28), microtiming, varios compases y patrones, y aplicar la velocity.

### DESK-28 · Grabación en vivo (2026-11-30)

- `AudioOutput::setRecording`/`popRecorded`/`droppedRecords`. El callback empuja `RecordedHit {pad, time}` a la cola de retorno y guarda `liveUntil_` para no duplicar el golpe en la misma pasada.
- `quantizeTick` (núcleo), `Pattern::hasInStep`/`clearStep`, `SequencerClock::position`/`frameOfTicks`.
- La ventana arma REC con Shift+Espacio, vacía los golpes grabados en cada iteración, los cuantiza con `SeqCursor::quantize` y retrasa el play hasta publicar la última edición (`playRequested`).
- Prueba manual (DESK-28): en SEQ pon un paso de referencia y sube el BPM. Arma REC con Shift+Espacio, da play con Espacio, toca pads en Perform y escucha cómo se repiten cuantizados en el compás siguiente. Después guarda y reabre. El harness (`harness_full.py` en el scratchpad de la sesión) es descartable y no forma parte del repositorio. Siguen pendientes la escucha humana, la entrada física y la consola.

### DESK-29 · Compases y velocity (2026-11-30)

- `Pattern::setBars`, `velocityInStep` y `adjustVelocity`, y `maxBars = 4`. `PadVoices::trigger` recibe la velocity: `Voice::level` es `velocity / 100`. `renderSequenced` pasa la velocity de cada evento.
- `SeqCursor::bar` y `absoluteStep()`. 1/3 cambian de compás, 2/4 la velocity, y BARS está en X EDIT.
- El lector del patrón admite ticks de 5 dígitos.
- Prueba manual: en SEQ, X hasta BARS y sube a 2. Cambia de compás con 3, pon pasos, baja la velocity de uno con 2, reproduce, guarda y reabre.

### DESK-30 y DESK-31 · Microtiming y 16 patrones (2026-11-30)

- `SequenceEvent::micro`, `Pattern::microInStep`/`nudge`, `playTime` y `quantizeHit` (sustituye a `quantizeTick`). `SequencerClock` ordena los golpes por tiempo real (`order_`, sin heap) y tiene `nextBarFrame`/`switchTo`.
- `AudioOutput::submitPattern(pattern, atNextBar)`: el callback retiene el patrón marcado y `renderSequenced(..., next)` cambia en la línea de compás. Un compás que cae justo en el final del bloque cambia al terminarlo (`<=`); no cambiar a `<`, que salta los compases alineados.
- La ventana guarda 16 patrones (`patterns`, `playingPattern`, `switchQueued`, `awaitingSwitch`). `loadKitPatterns` y `savePerformAssets` leen y escriben `pattern` y `pattern-NN`.
- `SeqField::Nudge`/`Pattern` en X EDIT. La cabecera muestra el tempo del patrón que suena y `PTNaa>bb` mientras espera el cambio.
- Prueba manual: en SEQ pon golpes en PTN01, sube el swing y mueve uno con NUDGE. Con X hasta PTN pasa a PTN02, pon otros golpes y cambia el BPM. Vuelve a PTN01, dale play y elige PTN02 a mitad de compás: debe entrar al empezar el siguiente. Graba con Q 50 %, guarda y reabre. El harness (`harness_ptn.py` y `ptn/analyze.py` en el scratchpad de la sesión) es descartable.

### DESK-32 · Copiar y vaciar patrones

En SEQ, pulsa I/X hasta COPY. Con L/A abre el destino, elige otra ranura y confirma. Prueba cancelar con K/B sobre un destino ocupado y confirma que sus golpes se conservan. Repite, acepta el reemplazo y comprueba tempo, swing, compases, velocity y NUDGE. En CLEAR, prueba cancelar y luego confirmar. Comprueba que la ranura conserva BPM, swing y compases hasta reabrir. Con el transporte en marcha, CLEAR sobre la ranura activa y COPY hacia una ranura activa o en cola deben mostrar STOP TRANSPORT FIRST. Guarda un kit nuevo, reábrelo y verifica la copia y la ranura vacía.

Verificación de esta sesión: `git diff --check`. Build y CTest de los tres presets, escucha y consola pendientes. Siguiente hito propuesto: ADR-026.

### DESK-33 · Cadena temporal en SONG

Prepara dos patrones con golpes y distinto tempo. En SEQ abre SONG con F1 o con J/Y desde PTN. Añade una cadena PTN01, PTN02, PTN01 y pulsa Start. Comprueba que cada entrada dura todos sus compases, que el orden se repite y que puedes detener la cadena desde Perform. Añade una ranura vacía, cancela un borrado, confirma otro y comprueba que una edición durante play se oye en el siguiente arranque. Al abrir otro kit, SONG debe quedar vacío.

`git diff --check` pasó y Python verificó 110 fronteras de compás a 110 BPM. Build y CTest pendientes. El protocolo de medición de latencia del siguiente hito está en SEQUENCER.

### DESK-34 · Analizador de latencia

Preparar un WAV PCM16 estéreo según SEQUENCER y ejecutar `python3 tools/measure_latency.py captura.wav`. Conservar la configuración, los umbrales y el informe por dispositivo. Pruebas sintéticas y negativas 4/4 con `python3 -B -m unittest discover -s tools -p test_measure_latency.py`. Falta la captura física en reloj común y separar el retraso del software.

La sonda de software se habilita con `--perform-dev --latency-probe`. Al cerrar imprime backend, bloque, frames, cota de espera y descartes. El comando y el método de interpretación están en SEQUENCER. El build, CTest y mediciones de la sonda están pendientes. El siguiente cambio se propuso en ADR-027.

### DESK-35 · Compensación de posición de REC

El callback entrega la posición corregida antes de Q y la identidad del snapshot que recibió cada disparo. La compensación de la aplicación sigue en cero hasta calibrar. Pendientes build, CTest y mediciones con referencia musical a Q 0 %. Siguiente propuesta: guardar y reabrir la cadena de SONG en ADR-028.

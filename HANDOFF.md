# Continuidad de desarrollo

## Último incremento

DESK-01 añade `--perform-dev`, una primera pantalla Perform pixel art con cuatro pads A01–A04 disparados por J/I/K/L (Y/X/B/A). Se separa del diagnóstico para conservar sus bindings. Los pads comparten el clip WAV sintético y una voz; no es aún un sampler con asignación de archivos ni polifonía. S0-05/S0-06 proporcionan la salida SDL2 y el WAV de prueba.

Cambios recientes en `src/ui`, `src/audio`, CMake, pruebas, README y archivos de seguimiento. La compilación Windows usa CMake 4.4.4, MSVC 19.52, SDK 10.0.26100 y SDL2 2.32.10.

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

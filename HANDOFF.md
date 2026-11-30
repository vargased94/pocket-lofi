# Continuidad de desarrollo

## Último incremento

S0-04 incorpora el perfil de desarrollo 8BitDo Ultimate C Bluetooth 80NB, conserva el perfil RG35XX Pro y permite usar el teclado. El adaptador prefiere dispositivos SDL GameController y muestra datos crudos si falta un mapeo. La tabla de posiciones SDL es común y las acciones independientes del dispositivo se exponen en `src/input/actions.hpp`. El modo `--anbernic-dev` mantiene la ventana 640 × 480 y el lienzo lógico 320 × 240 con el perfil nativo.

Cambios en `src/input`, `src/ui`, `config/devices`, el entry point, CMake, pruebas y especificaciones. Configuración y uso en README.md.

## Pruebas y pendientes

Debug, release y ASan/UBSan pasaron seis pruebas cada uno. Pasó el smoke test del modo RG35XX Pro también con el backend nativo. En otra ejecución nativa SDL detectó un Nintendo Switch Pro Controller, sin confirmar identidad ni pulsaciones físicas. Se verificaron teclado simulado y joystick virtual SDL en macOS arm64, incluidos ejes, zona muerta, posiciones, Start/Select, cuatro hombros, pulsaciones simultáneas, duración y desconexión. Ningún GUID ni índice físico del 80NB se fijó a partir de la simulación. S0-04 sigue abierto para registrar y confirmar el mapeo real del 80NB y de la RG35XX Pro. S0-05 puede avanzar mientras se obtiene acceso físico.

En una prueba física en macOS, SDL anunció repetidamente el mismo mando sin registrar pulsaciones del joystick. El diagnóstico permite ahora eventos del mando sin foco y registra desconexiones. La prueba sin el driver HIDAPI de Switch no enumeró el mando. Pendiente repetir con conexión Bluetooth estable o USB y confirmar eventos físicos.

Se añadió persistencia local de la posición de la ventana y una indicación en pantalla para probar teclado o mando. Debug, release y ASan/UBSan pasaron las seis pruebas. Sigue pendiente verificar eventos físicos con el mando conectado.

En macOS por USB, IOKit reconoce el 80NB como 8BitDo Ultimate C. SDL enumeró el dispositivo como joystick crudo y recibió un evento de hat con `SDL_JOYSTICK_HIDAPI=0 SDL_JOYSTICK_MFI=0`. En la prueba con los drivers predeterminados SDL enumeró cero dispositivos. El mapeo físico sigue pendiente.

Una captura USB con IOHID acotada al 8BitDo y sondeo explícito de SDL encontró el dispositivo (6 ejes, 15 botones y 1 hat), pero no registró cambios de botones ni ejes durante la captura. El valor inicial del hat no confirma una pulsación. El teclado se confirmó por prueba directa del usuario. Queda pendiente comparar con una sesión Bluetooth sin cable.

Investigación USB del 80NB: el dispositivo físico enumeró como `2dc8:3018`. Forzar temporalmente `SDL_GAMECONTROLLERTYPE=0x2dc8/0x3018=SwitchPro` hizo visible un joystick en el conteo de SDL 2.32.10, pero desapareció antes de que SDL pudiera abrirlo. El modo IOKit lo enumera sin eventos físicos verificados. Pendiente probar por Bluetooth con el driver normal y el cable desconectado. [Manual del 80NB](https://download.8bitdo.com/Manual/Controller/Ultimate/Ultimate-C-Bluetooth-Controller.pdf) · [Driver SDL2](https://github.com/libsdl-org/SDL/blob/release-2.32.10/src/joystick/hidapi/SDL_hidapi_switch.c)

Prueba física por Bluetooth: macOS registró 8BitDo UM C NS (2dc8:3018). SDL lo abrió como joystick crudo por IOKit (6 ejes, 16 botones, 1 hat). El usuario confirmó varios intentos de pulsación. No se observaron transiciones de botones ni ejes en el registro de Pocket Lo-Fi ni en la captura IOHID/SDL. El backend predeterminado enumeró cero joysticks y el driver Switch Pro forzado perdió el dispositivo antes de abrirlo.

Prueba nativa de macOS sin SDL: IOHID abrió un dispositivo Bluetooth para el VID/PID del 80NB. GameController no enumeró ningún mando y, durante una captura de 45 segundos, IOHID recibió cero informes y GameController cero callbacks. No se modificó el firmware. Queda pendiente comprobar el mando en una plataforma oficialmente compatible o repetir con un emparejamiento Bluetooth nuevo.

USB directo sin Bluetooth: HIDAPI abrió una sola interfaz del 80NB (2dc8:3018, uso 1/5). La escritura de 64 bytes del comando de estado Switch `80 01` devolvió 64, sin respuesta del mando. La sonda detuvo la inicialización y leyó durante 35 segundos, con cero informes. El descriptor USB del dispositivo declara 0x01/0x02 como entradas y 0x01/0x81 como salidas. El protocolo de activación de este modelo sigue sin verificar. No se modificó el firmware.

## Retomar en Windows

Clonar `https://github.com/vargased94/pocket-lofi.git` y trabajar desde `main`. Los presets `desktop-*` usan Unix Makefiles. Para un primer build en Windows con Visual Studio y CMake, usar un directorio de build nuevo y pasar `SDL2_DIR` si CMake no encuentra el paquete SDL2 2.32.10. El paquete debe corresponder a la arquitectura seleccionada.

```powershell
cmake -S . -B build/windows
cmake --build build/windows --config Debug
ctest --test-dir build/windows -C Debug --output-on-failure
.\build\windows\Debug\pocket-lofi.exe --anbernic-dev
```

Si se enlaza SDL2 dinámicamente, asegurar que la DLL esté junto al ejecutable o en PATH. Estos pasos están pendientes de verificación en Windows. El primer objetivo físico es probar el 80NB por USB con Bluetooth desconectado y confirmar pulsaciones fuera de la aplicación. Después, abrir el diagnóstico de Pocket Lo-Fi y registrar nombre, GUID, Start/Select y ejes tal como los informa SDL. El usuario confirmó funcionamiento del mando en Switch. S0-04 sigue abierto.

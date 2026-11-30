# Sprint 0 — Hardware Foundation
Estado: en curso. No implementar secuenciador ni FX todavía.

- [ ] S0-01 identificar firmware, uname -m, ABI de userspace, libc, SDL2, permisos, rutas SD, audio y controles. No flashear sin backup y autorización.
- [x] S0-02 inicializar Git y CMake C++20; fijar dependencias y revisar licencias; crear presets desktop-debug/release/sanitizers.
- [x] S0-03 ventana lógica 320×240, tema Amber, render nearest neighbor, cierre limpio.
- [ ] S0-04 diagnóstico desktop por teclado completado en Windows; L3/R3 no tienen bindings. El usuario descartó el 80BitDo; no usarlo ni investigarlo. Retomar la validación física de botones, sticks, chords, releases y desconexión con los controles integrados de RG35XX Pro.
- [x] S0-05 salida estéreo SDL2 completada en Windows: tono 440 Hz, −24 dBFS, duración 1 s y fades de 10 ms, disparado con P. Formato negociado visible y audible confirmado por el usuario: 48000 Hz, float32, 2 canales, 512 frames. CTest cubre límites, NaN/Inf, ausencia de heap en callback y apertura/cierre; 7/7 pasan. La confirmación física en la RG35XX Pro queda pendiente del gate de consola.
- [x] S0-06 en Windows desktop: WAV PCM16 sintético en memoria, validación RIFF/chunks, carga y conversión a float estéreo fuera del callback, reproducción con V. CTest verifica WAV válido, truncado y formato no admitido, finitud, silencio al final y cero operaciones de heap durante render. El usuario confirmó que lo oye; audio físico en RG35XX Pro pendiente.
- [ ] S0-07 configurar toolchain/sysroot según firmware; ejecutar binario físicamente y registrar pasos reproducibles.
- [ ] S0-08 medir p50/p99/max callback, deadlines, RSS, FPS y latencia física si hay equipo; prueba 30 minutos y carga de UI.

Gate: desktop build/test reproducible y evidencia física de audio/input/display; si no hay consola o toolchain, declarar gate pendiente. No marcar tareas por simulación.

Comandos desktop verificados en macOS arm64: `cmake --preset desktop-debug`, `cmake --build --preset desktop-debug`, `ctest --preset desktop-debug`. También disponibles `desktop-release` y `desktop-sanitizers`. ARM preset después de verificar ABI.

Actualización de la prueba física USB Windows (2026-11-29): con Steam cerrado y Bluetooth desconectado, el Control Center leyó el mando en modo 057e:2009: cero botones en reposo, +, −, L, R, ZL, ZR verificados individualmente, cuatro direcciones de ambos sticks y regreso al centro. Pocket Lo-Fi con WGI predeterminado mostró varios botones raw como sostenidos y eventos reiterados en reposo, pese a sticks centrados. Con SDL_JOYSTICK_WGI=0, SDL no enumeró el mando con HIDAPI Switch habilitado, tanto con RawInput desactivado como sin fijar esa variable. joy.cpl no abrió una ventana; no cuenta como verificación positiva ni negativa de entrada nativa. S0-04 sigue abierto; el usuario repitió + en SDL y reportó el mismo resultado que en reposo, sin transición distinguible. No fijar mapping; investigar el backend y la discrepancia sin repetir esta prueba física.

Prueba de teclado físico en Pocket Lo-Fi Windows (2026-11-29): el usuario reportó haber completado las teclas y ejes disponibles; el registro SDL contiene transiciones de NORTH, WEST, SOUTH, EAST, L1, L2, R1, R2, cruceta, SELECT, START y MENU. La ventana mostró valores de eje durante la prueba. L3 y R3 quedaron pendientes: el diagnóstico no les asigna teclas. Esta prueba confirma el camino de teclado y no resuelve el ruido del 80NB en SDL.

Alcance acordado (2026-11-29): usar teclado durante el desarrollo desktop y diferir controles físicos hasta probar la consola RG35XX Pro. S0-04 no bloquea el audio desktop.
S0-05 verificado en Windows desktop (2026-11-29). El tono se oyó. Para CTest se añadió SDL2/lib/x64 al PATH del proceso; resultado 7/7. Falta la verificación de salida de audio en la RG35XX Pro.
S0-06 verificado en Windows desktop (2026-11-29): el usuario oyó el WAV sintético al pulsar V. Build Debug limpio y CTest 7/7; la app se ejecutó con SDL2/lib/x64 en PATH. Falta la verificación física en RG35XX Pro.

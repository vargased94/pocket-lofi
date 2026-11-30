# Sprint 0 — Hardware Foundation
Estado: en curso. No implementar secuenciador ni FX todavía.

- [ ] S0-01 identificar firmware, uname -m, ABI de userspace, libc, SDL2, permisos, rutas SD, audio y controles. No flashear sin backup y autorización.
- [x] S0-02 inicializar Git y CMake C++20; fijar dependencias y revisar licencias; crear presets desktop-debug/release/sanitizers.
- [x] S0-03 ventana lógica 320×240, tema Amber, render nearest neighbor, cierre limpio.
- [ ] S0-04 diagnóstico de botones/sticks y registro de mapping real; probar chords y releases. Diagnóstico desktop implementado y verificado con SDL virtual. Incluye perfiles 80NB y RG35XX Pro, teclado, acciones posicionales, zona muerta configurable y modo desktop de 320×240. Windows PnP enumera el 80NB como gamepad HID (`2dc8:3018`) y Pocket Lo-Fi SDL lo abre raw, sin mapeo GameController (GUID `03009C25C82D00001830000000007700`). En la sesión USB actual no aparecieron líneas `BUTTON` en stdout ni cambios en el evento raw/ejes en pantalla pese a varias pulsaciones y movimientos; PnP siguió en estado Iniciado. El usuario reporta que antes el detector existente sí funcionó por USB en esta PC; hay que averiguar la diferencia y verificar entradas fuera de las apps. No fijar mapping sin eventos físicos observados.
- [ ] S0-05 salida estéreo SDL2, seno a nivel seguro (-24 dBFS), fade, mostrar formato negociado; callback sin heap/locks/I/O.
- [ ] S0-06 cargar WAV de prueba generado localmente y reproducir con botón.
- [ ] S0-07 configurar toolchain/sysroot según firmware; ejecutar binario físicamente y registrar pasos reproducibles.
- [ ] S0-08 medir p50/p99/max callback, deadlines, RSS, FPS y latencia física si hay equipo; prueba 30 minutos y carga de UI.

Gate: desktop build/test reproducible y evidencia física de audio/input/display; si no hay consola o toolchain, declarar gate pendiente. No marcar tareas por simulación.

Comandos desktop verificados en macOS arm64: `cmake --preset desktop-debug`, `cmake --build --preset desktop-debug`, `ctest --preset desktop-debug`. También disponibles `desktop-release` y `desktop-sanitizers`. ARM preset después de verificar ABI.

# Sprint 0 — Hardware Foundation
Estado: pendiente. No implementar secuenciador ni FX todavía.

- [ ] S0-01 identificar firmware, uname -m, ABI de userspace, libc, SDL2, permisos, rutas SD, audio y controles. No flashear sin backup y autorización.
- [ ] S0-02 inicializar Git y CMake C++20; fijar dependencias y revisar licencias; crear presets desktop-debug/release/sanitizers.
- [ ] S0-03 ventana lógica 320×240, tema Amber, render nearest neighbor, cierre limpio.
- [ ] S0-04 diagnóstico de botones/sticks y registro de mapping real; probar chords y releases.
- [ ] S0-05 salida estéreo SDL2, seno a nivel seguro (-24 dBFS), fade, mostrar formato negociado; callback sin heap/locks/I/O.
- [ ] S0-06 cargar WAV de prueba generado localmente y reproducir con botón.
- [ ] S0-07 configurar toolchain/sysroot según firmware; ejecutar binario físicamente y registrar pasos reproducibles.
- [ ] S0-08 medir p50/p99/max callback, deadlines, RSS, FPS y latencia física si hay equipo; prueba 30 minutos y carga de UI.

Gate: desktop build/test reproducible y evidencia física de audio/input/display; si no hay consola o toolchain, declarar gate pendiente. No marcar tareas por simulación.

Comandos objetivo (a crear): `cmake --preset desktop-debug`, `cmake --build --preset desktop-debug`, `ctest --preset desktop-debug`. ARM preset después de verificar ABI.

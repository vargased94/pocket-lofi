# Tareas

Sprint 0 definido en [SPRINT_0.md](docs/development/SPRINT_0.md). P0 indica trabajo que habilita el sprint o su gate. P1 indica hitos del sprint con dependencias propias. Todo el código requiere la aprobación de inicio solicitada por el usuario.

| ID | Estado | Prioridad | Depende de | Entrega y criterio de aceptación | Modelo y razonamiento |
|---|---|---|---|---|---|
| INIT-01 | Completada | P0 | — | Revisar especificaciones, inventariar herramientas y registrar plan, resultados y bloqueos. | Luna Medium para documentación, Astra High para revisión de arquitectura |
| S0-01 | Pendiente | P0 | Acceso a consola | Registrar firmware, kernel, ABI de userspace, libc, SDL2, rutas/permisos SD y dispositivos de audio y controles. | Luna Medium para inventario, Sol High si el ABI resulta ambiguo |
| S0-02 | Completada | P0 | — | Inicializar Git y preparar C++20/CMake, presets desktop debug/release/sanitizers y prueba headless positiva y negativa. Registrar las versiones y licencias de dependencias usadas. Ejecutar configure/build/CTest y sanitizers aplicables. | Sol Medium, High si se complica la integración |
| S0-03 | Pendiente | P1 | S0-02 | Ventana SDL2 lógica 320×240 con escalado entero nearest-neighbor cuando el destino lo permita y cierre limpio. Grid pixel art y Amber inicial. Validar ocho paletas y rechazo de datos inválidos, con fallback Amber. | Sol Medium, High para integración de temas y escalado |
| S0-04 | Pendiente | P1 | S0-03, consola para cierre | Diagnóstico SDL2 con teclado desktop, botones, sticks, deadzone, chords, releases y desconexión. Registrar mapa y confirmar todos los controles físicamente antes de cerrar. | Sol Medium, High para diagnosticar chords o releases |
| S0-05 | Pendiente | P0 | S0-02 | Salida SDL2 estéreo con seno de −24 dBFS y fades. Mostrar formato negociado. Pruebas deterministas de amplitud, límites, NaN/Inf y ausencia de asignaciones en callback. Verificar fallos de apertura y cierre seguro. | Sol High, revisión Astra High del callback si quedan dudas de negociación o cierre |
| S0-06 | Pendiente | P1 | S0-04 para controles, S0-05 | Reproducir por botón un WAV PCM16 sintético generado localmente. Cargar y preparar antes del callback, probar archivo válido y rechazar truncados o no admitidos. Verificar final, silencio posterior y vida útil. | Sol High, revisión Astra High si cambia la propiedad de buffers |
| S0-07 | Pendiente | P0 | S0-01, S0-06 | Fijar toolchain y sysroot acordes al firmware. Verificar ELF, intérprete y bibliotecas. Registrar compilación reproducible y arranque real con display, input y audio. | Sol High, Astra High ante incompatibilidad de ABI o enlazado sin resolver |
| S0-08 | Pendiente | P0 | S0-07 | Ejecutar 30 min con carga de UI. Registrar p50/p99/máximo de callback, deadlines, RSS y FPS; medir latencia física si hay equipo y registrar método. Objetivos p99 <50% del bloque y cero deadlines perdidos. | Sol High para analizar mediciones, Astra High ante regresiones sin explicar |

S0-02 tiene historial Git nuevo y los tres presets verificados en macOS arm64. S0-01 puede avanzar en paralelo al trabajo desktop cuando haya consola. Para el audio usar 48 kHz/512 frames como punto de partida y 256 como prueba posterior. Confirmar política de negociación antes de fijar el comportamiento de S0-05. Registrar método y configuración según [TESTING](docs/development/TESTING.md).

El gate exige configure/build/test reproducible en desktop y evidencia física de señal y WAV, controles y display. Las pruebas de desktop habilitan iteración y dejan pendiente la verificación física. Secuenciador, sampler polifónico, FX, mixer y almacenamiento completo quedan en el backlog del [roadmap](docs/development/ROADMAP.md).

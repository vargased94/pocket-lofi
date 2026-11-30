# Hybrid Controls y Theme Engine
Perform: Y X B A disparan cuatro pads en ese orden; L1/L2/R1/R2 seleccionan grupos 1–4. Híbrido aprobado: propuesta de implementación, al presionar hombro activar grupo inmediatamente; tap sin interpretación fija grupo, hold o chord usado restaura grupo previo al soltar. Umbral inicial 200ms pendiente de ergonomía; resolver hombros simultáneos con pila de gestos y pruebas. Release usa identidad original del trigger. Cruceta selecciona sin disparar. Sticks pitch/volumen y FX XY, deadzone 12% configurable. No auto-repeat de pads; navegación 300/70ms propuesta.

Global: Start transporte; Select sostenido shift (sticky opcional); Select+Start REC; +Y Perform, +X Chop, +B Seq, +A FX, +L1 Mixer, +L2 Browser, +R1 Projects, +R2 Settings; +Up Undo, +Down Redo, +Left/Right banco. Estos globales prevalecen: búsqueda y menú contextual FILE deben tener otros gestos (conflicto detectado en propuesta anterior, pendiente resolver). Menu si firmware permite. No interrumpir audio al navegar.

Chop: cruceta cursor, A preview, B cancelar, X corte, Y asignar, hombros marcadores. Seq: cruceta cursor, A insertar, B quitar, X parámetros, Y preview, hombros compases/patrones. FX: cruceta parámetro/valor, A enable, B disable, X momentáneo, Y presets. Mixer: cruceta canal/volumen, A mute, X solo, Y bus. FILE: cruceta navegación, A cargar, B volver, X preview, Y favorito, hombros categorías/páginas. Settings y Projects subpantallas. Atajos avanzados pendientes.

Desktop: Y/X/B/A = J/I/K/L, hombros 1–4, flechas cruceta, Shift Select, Space Start, Esc Menu, WASD/TFGH sticks. Verificar conflictos de teclado. SDL2 mapping calibrado por dispositivo, remapeable JSON.

El modo aislado `--perform-dev` usa J/I/K/L para disparar los pads visibles A01–A04 como Y/X/B/A; no activa las acciones de diagnóstico direccionales. La pantalla de diagnóstico mantiene sus bindings actuales. Esta ruta desktop inicial comparte un clip sintético mono y una sola voz.

UI nativa 320×240 lógica, 2× nearest neighbor objetivo, bitmap font con licencia, grid 4px, sin gradientes. Pantallas PERFORM CHOP SEQ FX MIX FILE; header transporte, footer navegación. Waveform, PadGrid, StepGrid, VUMeter, FileList, teclado virtual. Ocho temas JSON en assets/themes; cambio en vivo y persistencia, validar contraste y colores. No usar color como único indicador. Prototipos previos eran visuales y silenciosos.

## Diagnóstico de desarrollo · Sprint 0

`src/input/actions.hpp` define las posiciones y los roles compartidos sin SDL. El adaptador SDL normaliza por posición física con `SDL_GAMECONTROLLER_USE_BUTTON_LABELS=0`. Los roles Start y Select vienen de los controles SDL Start y Back, que deben corresponder a + y − en el 80NB. Los hombros SDL y los dos triggers se convierten en L1/R1 y L2/R2. Los sticks conservan sus valores con zona muerta por eje. No se fijan índices crudos ni GUID específicos del 80NB.

El perfil de desarrollo 80NB y el perfil nativo RG35XX Pro se mantienen en `config/devices`. CMake valida e incorpora la zona muerta y el umbral de pulsación larga. El adaptador usa un joystick a la vez y prefiere uno con mapeo SDL. Si el dispositivo carece de mapeo, se conservan diagnóstico crudo y teclado, sin convertir índices desconocidos en acciones musicales.

Las acciones se mantienen mientras cualquier fuente las sostenga. Se suprimen repeticiones de teclado. La pérdida de foco cancela el estado del teclado y la desconexión cancela los estados del mando. El diagnóstico distingue liberaciones cortas y largas con timestamps SDL. Las combinaciones y los cambios de estado se observan juntos sin aplicar todavía prioridades de navegación, selección de grupos ni reloj musical. Equipos físicos 80NB y RG35XX Pro pendientes de registro.

# Hybrid Controls y Theme Engine
Perform: Y X B A disparan cuatro pads en ese orden; L1/L2/R1/R2 seleccionan grupos 1–4. Híbrido aprobado: propuesta de implementación, al presionar hombro activar grupo inmediatamente; tap sin interpretación fija grupo, hold o chord usado restaura grupo previo al soltar. Umbral inicial 200ms pendiente de ergonomía; resolver hombros simultáneos con pila de gestos y pruebas. Release usa identidad original del trigger. Cruceta selecciona sin disparar. Sticks pitch/volumen y FX XY, deadzone 12% configurable. No auto-repeat de pads; navegación 300/70ms propuesta.

Global: Start transporte; Select sostenido shift (sticky opcional); Select+Start REC; +Y Perform, +X Chop, +B Seq, +A FX, +L1 Mixer, +L2 Browser, +R1 Projects, +R2 Settings; +Up Undo, +Down Redo, +Left/Right banco (en Perform, Select+Up/Down son ahora skip-back y ROLL; ver «Perform: skip-back y ROLL»). Estos globales prevalecen: búsqueda y menú contextual FILE deben tener otros gestos (conflicto detectado en propuesta anterior, pendiente resolver). Menu si firmware permite. No interrumpir audio al navegar.

Chop: cruceta cursor, A preview, B cancelar, X corte, Y asignar, hombros marcadores. Seq: cruceta cursor, A insertar, B quitar, X parámetros, Y preview, hombros compases/patrones. FX: cruceta parámetro/valor, A enable, B disable, X momentáneo, Y presets. Mixer: cruceta canal/volumen, A mute, X solo, Y bus. FILE: cruceta navegación, A cargar, B volver, X preview, Y favorito, hombros categorías/páginas. Settings y Projects subpantallas. Atajos avanzados pendientes.

Desktop: Y/X/B/A = J/I/K/L, hombros 1–4, flechas cruceta, Shift Select, Space Start, Esc Menu, WASD/TFGH sticks. Verificar conflictos de teclado. SDL2 mapping calibrado por dispositivo, remapeable JSON.

El modo aislado `--perform-dev` usa J/I/K/L para disparar cuatro pads como Y/X/B/A y 1–4 para cambiar de grupo y arriba/abajo, Shift+izquierda/derecha o A–D para cambiar de banco; no activa las acciones de diagnóstico direccionales. La pantalla de diagnóstico mantiene sus bindings actuales. Por defecto los pads comparten un clip sintético mono. Con `--pad ID FILE`, cada pad asignado muestra el nombre del archivo y reproduce el WAV preparado al arrancar. La cuadrícula muestra los 16 pads como cuatro filas de grupo. Perform sigue la geometría y la tipografía DejaVu Sans Mono 2.37 de la referencia del Design Kit. La geometría conserva la cuadrícula lógica de 320 × 240. El atlas suavizado se dibuja píxel a píxel en la salida fija de 640 × 480, sin solicitar HiDPI. La cabecera muestra tasa, grupo y bloque reales; la fila inferior navega entre ocho pantallas con clic, Tab y Shift+Tab. Los acordes de Shift con J/I/K/L o 1–4 seleccionan la pantalla correspondiente. Esc regresa a Perform. Chop está conectado al motor; los demás motores están pendientes. Navegar conserva las voces que ya suenan. Las flechas izquierda y derecha o un clic seleccionan un pad visible sin disparar. La forma de onda usa extremos del PCM estéreo preparado, resumidos en main al abrir la ventana. HELD indica que la tecla sigue presionada. `--wav FILE` sigue disponible para A01. Cada pad tiene una voz one-shot. Los disparos distintos dentro de un bloque se conservan, y los repetidos del mismo pad se coalescen.

UI nativa 320×240 lógica, 2× nearest neighbor objetivo, bitmap font con licencia, grid 4px, sin gradientes. Pantallas PERFORM CHOP SEQ FX MIX FILE; header transporte, footer navegación. Waveform, PadGrid, StepGrid, VUMeter, FileList, teclado virtual. Ocho temas JSON en assets/themes; cambio en vivo y persistencia, validar contraste y colores. No usar color como único indicador. Prototipos previos eran visuales y silenciosos.

## Diagnóstico de desarrollo · Sprint 0

`src/input/actions.hpp` define las posiciones y los roles compartidos sin SDL. El adaptador SDL normaliza por posición física con `SDL_GAMECONTROLLER_USE_BUTTON_LABELS=0`. Los roles Start y Select vienen de los controles SDL Start y Back, que deben corresponder a + y − en el 80NB. Los hombros SDL y los dos triggers se convierten en L1/R1 y L2/R2. Los sticks conservan sus valores con zona muerta por eje. No se fijan índices crudos ni GUID específicos del 80NB.

Botones frontales ([ADR-040](../decisions/ADR-040.md)): la app llama A a East y B a South. `--face-buttons positions` (por defecto) sigue la convención de SDL (A de SDL abajo). `--face-buttons labels` intercambia solo A y B de SDL para mapeos que siguen la letra impresa, como el de muOS en la RG35XX Pro (A a la derecha); los lanzadores del port lo usan. `faceAction` y su inversa `faceButton` en `src/input/actions.hpp` son el único punto de traducción, también para el harness e2e.

El perfil de desarrollo 80NB y el perfil nativo RG35XX Pro se mantienen en `config/devices`. CMake valida e incorpora la zona muerta y el umbral de pulsación larga. El adaptador usa un joystick a la vez y prefiere uno con mapeo SDL. Si el dispositivo carece de mapeo, se conservan diagnóstico crudo y teclado, sin convertir índices desconocidos en acciones musicales.

Las acciones se mantienen mientras cualquier fuente las sostenga. Se suprimen repeticiones de teclado. La pérdida de foco cancela el estado del teclado y la desconexión cancela los estados del mando. El diagnóstico distingue liberaciones cortas y largas con timestamps SDL. Las combinaciones y los cambios de estado se observan juntos sin aplicar todavía prioridades de navegación, selección de grupos ni reloj musical. Equipos físicos 80NB y RG35XX Pro pendientes de registro.

El prototipo de escritorio incluye las 16 vistas del Design Kit y un teclado virtual de 48 caracteres. Los botones contextuales F1–F3 conectan las vistas secundarias y Esc regresa a la pestaña de origen. Projects abre el teclado virtual para nombrar un kit y usa F2 para guardarlo. FILE asigna un WAV al pad seleccionado con clic o Enter. Flechas mueven el cursor, L inserta, I borra, J añade espacio, K cancela y Enter confirma el borrador. Se puede clicar cada tecla y los botones de confirmar o cancelar.

En Perform, un mando con mapeo SDL usa la cruceta para seleccionar cualquiera de los 16 pads del banco activo sin disparar. Select+L2 abre el selector dedicado de WAV desde Perform con el destino fijado; desde las demás pantallas abre FILE. La cruceta recorre la lista, A abre o asigna y B sube de carpeta o vuelve a Perform desde la carpeta inicial. Los atajos de Select tienen prioridad. En escritorio, Shift+2 abre el selector equivalente y flechas, Enter y K permiten operarlo sin ratón. El mapeo físico integrado de RG35XX Pro queda pendiente de validación.

En Chop, la cruceta izquierda/derecha mueve el cursor rojo. Arriba/abajo eligen el parámetro marcado con `>`: STEP, PITCH, REV, LOOP, GATE, CHOKE, PROFILE, SLICES, ZOOM, MODE, KEYS o TAG, con PITCH seleccionado al entrar; la lista da la vuelta. L2 y R2 cambian su valor:

- STEP pasa entre 100 ms, 10 ms, 1 ms y un frame; L2 lo hace más fino.
- PITCH cambia un semitono, hasta ±24.
- REV, LOOP y GATE se alternan con cualquiera de los dos botones.
- CHOKE va de OFF a 16.
- SLICES divide la región en 1–16 partes iguales, sin superar el número de frames.
- ZOOM amplía la onda 1×–16× alrededor del cursor, siempre dentro del clip.
- MODE (ADR-038) recorre EQUAL, 1/4, 1/8, 1/16 y HITS y da la vuelta. Fuera de EQUAL, SL muestra `--`: los modos de rejilla cortan una nota al BPM del patrón editado en SEQ y HITS corta en los ataques detectados.
- KEYS (ADR-038) recorre OFF, CHROM, MAJOR, MINOR, DORIAN y PENTA y da la vuelta. Activo, Y asigna la región entera a 16 pads consecutivos en escala; si no cabe en ±24 semitonos, avisa «KEYS OUT OF PITCH RANGE».
- TAG (ADR-039) es el color del pad: OFF o 1–6. En Perform se ve como una franja en el pad, con colores de la paleta del tema actual.
- La línea de estado muestra `SL`, `MODE`, `KEYS`, `TAG` y cuántos pads ocupará la asignación.

Select+Arriba/Abajo (Shift+flechas en escritorio) deshacen y rehacen hasta 32 cambios de región, sonido, cortes, MODE, KEYS o TAG; el cursor, el paso y el zoom no se registran. Con cortes, A preescucha el corte bajo el cursor e Y los asigna a pads consecutivos desde el destino, siempre que quepan hasta D16. El pie indica si X marcará START o END.

X marca primero el inicio y después el fin. L1 y R1 marcan directamente inicio y fin. Un inicio posterior al fin actual abre una región hasta el final del clip; un fin anterior al inicio se rechaza. A preescucha la región con su pitch y su modo; una preescucha en loop sigue hasta que B la detiene. Y elige el pad destino. Al elegir destino, la cruceta cambia de pad (izquierda/derecha) o de banco (arriba/abajo), A o Y confirman y B cancela. El destino empieza en el pad siguiente; si se elige el propio pad de origen, se actualizan su región, su pitch y su modo. En Perform, un pad en loop sin gate arranca con la primera pulsación y se detiene con la siguiente. Un pad con gate suena mientras se mantiene, aunque cambies de banco, y se apaga al soltarlo con un fundido de 2 ms. Perder el foco, cambiar de pantalla o desconectar el mando sueltan los pads mantenidos. Mantener Start 0,5 s (Espacio en escritorio) desde cualquier pantalla, salvo el teclado virtual, dispara el pánico. La pulsación corta de Start alterna play/stop del secuenciador. Select+Start (Shift+Espacio) arma o desarma REC; con REC armado, los pads tocados mientras suena el transporte se graban en el patrón.

En SEQ, las filas son los 16 pads del banco activo, con 8 visibles, y las columnas son las 16 semicorcheas:

- la cruceta mueve el cursor;
- A inserta un paso y B lo borra;
- Y preescucha el pad de la fila;
- X edita el BPM, después el swing, después la cuantización de grabación (Q, 0–100 % en pasos de 5), después los compases (BARS 1–4), después NUDGE y después PTN, y vuelve a la cuadrícula; mientras edita, la cruceta cambia el valor y B termina. En NUDGE, izquierda/derecha mueven ±5 ticks y arriba/abajo ±1 los golpes de la celda (−119 a +119). En PTN, la cruceta elige PTN01–PTN16; si suena otro, el cambio entra en el compás siguiente y la cabecera muestra `PTN01>02` mientras espera.
- Después de PTN, X ofrece COPY y CLEAR. A abre el diálogo, la cruceta elige el destino de COPY, A confirma y B cancela. Reemplazar un patrón con golpes pide una segunda confirmación.
- Después de CLEAR, X ofrece RECALL (ADR-036). A (teclado L) inserta los golpes de la última pasada tocada sobre el patrón editado con el transporte en marcha, esté o no armado REC, cuantizados con el Q del patrón. No duplica golpes. Sin golpes avisa «NOTHING TO RECALL / PLAY PADS WITH PLAY ON», y con el patrón lleno, «PATTERN FULL».
- Desde el campo PTN, Y abre SONG, igual que F1 en escritorio. En SONG, cruceta arriba/abajo elige la entrada, izquierda/derecha cambia PTN, A añade, X pide confirmar el borrado y B cancela o vuelve a SEQ. Start corto inicia la cadena o detiene el transporte.
- L1/R1 cambian el compás visible y L2/R2 bajan o suben 5 la velocity del golpe bajo el cursor. La cabecera muestra VEL, MT (microtiming), BAR n/m y el banco.

En escritorio se usan flechas, L, K, J e I. Con el mando, B se queda en SEQ en lugar de salir. El cabezal es una barra sobre la columna que suena, y la cabecera muestra el BPM del patrón que suena, el patrón (PTN01 o PTN01>02) y PLAY/STOP. En escritorio se usan flechas, L, K, I, J y 1–4, y un clic en la onda mueve el cursor. Select+Y vuelve a Perform y, en teclado, también Esc. Los acordes Select siguen siendo globales.

SETTINGS (ST-01): cruceta arriba/abajo elige THEME o REC OFFSET; izquierda/derecha cambian el valor (los temas dan la vuelta; REC OFFSET 0–50 ms) y L2/R2 suman o restan 10 ms. Se guarda al instante en `DATA/config/settings` y se carga al arrancar; `--theme` explícito tiene prioridad. AUDIO, DATA y VERSION son informativos.

GROOVE (GR-01, SEQ F2 o Select+izquierda): la cruceta elige una plantilla de swing (STRAIGHT 50 %, LIGHT 54 %, MEDIUM 58 %, HEAVY 62 %, LAZY 66 %, MAXIMUM 75 %) y A la aplica al patrón editado; la plantilla activa se resalta. SYSTEM, MIDI y POWER (SY-01, SETTINGS F1/F2/F3 o Select+derecha/izquierda/abajo) son de solo lectura: versión, audio negociado, pantalla y carpeta de datos; estado MIDI (fuera de la 1.0); batería con `SDL_GetPowerInfo` y la sugerencia de subir `AUDIO_FRAMES` si cruje. SYSTEM tiene además las filas AUDIO LOAD y MEMORY (ADR-039; ver «Monitor de SYSTEM»).

## Controles de SMP-02 (ADR-036 a ADR-039)

### Perform: skip-back y ROLL

- **Select+Arriba** (teclado: **Shift+Arriba**) pide el skip-back de los últimos 30 s del master al pad seleccionado ([ADR-036](../decisions/ADR-036.md)). La línea de estado muestra `SKIP-BACK TO A01`, después `SAVING SKIP-BACK`, y la toma se guarda como `SKIP-NNN.wav`. Sin audio reciente avisa «NOTHING PLAYED IN THE LAST 30 S».
- **Select+Abajo** (teclado: **Shift+Abajo**) recorre ROLL OFF → 1/8 → 1/16 → 1/32 ([ADR-037](../decisions/ADR-037.md)). Con ROLL activo, la cabecera de Perform muestra `ROLL 1/16` en color de acento y cada pad mantenido repite en esa división. El estado indica `ROLL 1/16 / HOLD A PAD` o `ROLL OFF`.
- **Cambio de controles.** Antes, Select+Arriba/Abajo cambiaba de banco con el mando, igual que Select+Izquierda/Derecha. Ahora el banco sigue en **Select+Izquierda/Derecha** con el mando y, en el teclado, en Arriba/Abajo sin Shift, Shift+Izquierda/Derecha o un clic en los botones de banco.
- **Pie.** Con mando: `DPAD PAD  SEL+L2 LOAD  SEL+UP SKIP-BACK  SEL+DOWN ROLL`; en teclado: `ARROWS PAD/BANK  SHIFT+2 LOAD  SHIFT+UP SKIP  SHIFT+DOWN ROLL`.
- **Color.** Los pads con TAG muestran una franja con la paleta del tema actual ([ADR-039](../decisions/ADR-039.md)): acento, primer plano, apagado y sus mezclas, sin colores fuera de los ocho temas. Es una etiqueta de organización, no un indicador de estado.

### RECORD

La página RECORD (FILE → F1) suma dos acciones a A (teclado L), que graba 5 s del master:
- **X** (teclado **I**): skip-back de 30 s al pad seleccionado, igual que Select+Arriba en Perform (ADR-036).
- **Y** (teclado **J**): aplanar el pad seleccionado (FLATTEN, [ADR-038](../decisions/ADR-038.md)) en `FLAT-NNN.wav`. Mientras se guarda otra toma avisa «STILL SAVING / TRY AGAIN»; con un pad vacío, «NO WAV ON PAD».

El pie muestra `A REC 5 S  X SKIP-BACK 30 S  Y FLATTEN PAD  B BACK` con mando y `L REC 5 S  I SKIP-BACK 30 S  J FLATTEN PAD  ESC BACK` en teclado.

### MIX: DUCK y SIDECHAIN

En la vista BUSES (quinta vista de L1/R1), [ADR-039](../decisions/ADR-039.md):
- **DUCK.** Y (teclado J) recorre VOL → FILTER → DRIVE → **DUCK**. En DUCK, izquierda/derecha y L2/R2 cambian la profundidad en pasos de 10 %, de 0 a 100.
- **Fila SIDECHAIN.** Va después de los buses A/B/C: Arriba desde el bus A llega a ella y Abajo vuelve al bus A. **Y** alterna **KEY** y **REL**, y la cabecera lo indica (`BUSES  SIDECHAIN KEY` o `RELEASE`).
  - KEY: izquierda/derecha mueven un pad y L2/R2 un banco; OFF queda antes de A01.
  - REL: izquierda/derecha y L2/R2 eligen 60, 100, 150, 200, 250, 300, 400 o 500 ms.
  - A y X no actúan en esta fila; los acordes de Select siguen siendo globales.

### Monitor de SYSTEM

SYSTEM pasa de seis a ocho filas, con un paso de 20 px ([ADR-039](../decisions/ADR-039.md)):
- **AUDIO LOAD:** media y pico de la carga del callback en el último segundo, calculados con la diferencia del histograma de `CallbackLoad` (CON-06), y el contador `LATE` de bloques fuera de plazo. Sin bloques muestra `NO AUDIO BLOCKS`.
- **MEMORY:** `RSS`, `KIT` (MB de audio del kit) y `SKIP` (MB del anillo de skip-back). En Linux la RSS sale de `/proc/self/statm`; en macOS es el pico de `getrusage`, no la RSS actual.

Se refresca una vez por segundo y solo mientras la página está visible. El callback no cambia: solo actualiza los contadores atómicos que ya existían.

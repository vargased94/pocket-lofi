# Pocket Lo-Fi

*[English](README.md)* · Versión en español del README técnico de escritorio.

Sampler portátil offline para Anbernic RG35XX Pro, inspirado en el flujo SP-404 y la estética M8/Game Boy. Identidad y DSP originales. Prototipo SDL2 de escritorio con sampler, navegación e importación de kits. La validación de Sprint 0 en la consola sigue pendiente.

## Inicio
1. Leer AGENTS.md (también aplica a Claude Code).
2. Leer docs/VISION.md, docs/architecture/SYSTEM.md y docs/development/ROADMAP.md.
3. Consultar TASKS.md y HANDOFF.md para el incremento de escritorio y los pendientes de Sprint 0.
4. Registrar firmware, ABI, audio y controles reales antes de prometer compatibilidad.

Objetivo: C++20, CMake, SDL2, desktop primero y Linux ARM según ABI comprobado. Licencia [MIT](LICENSE). No se incluyen samples comerciales ni código de terceros.

Las filosofías híbridas de controles, sampling, groove, FX, mixer, storage y arquitectura están aprobadas. Los valores numéricos y dependencias son objetivos revisables mediante ADR. Ver docs/decisions/README.md.

## Build de diagnóstico
Requiere un compilador C++20, CMake 3.21 o superior, Make y SDL2 2.32.10 con su configuración CMake. En macOS arm64 se verificó con Apple Clang 21.0.0 y CMake 4.5.1. CMake/CTest (BSD-3-Clause) se usa como herramienta externa. SDL2 (Zlib) se enlaza con la aplicación para crear la ventana y renderizar. El build toma las paletas JSON de `assets/themes` y valida sus colores antes de incorporarlas al ejecutable.

```sh
cmake --preset desktop-debug
cmake --build --preset desktop-debug
ctest --preset desktop-debug
./build/desktop-debug/pocket-lofi
```

La ventana abre en Amber. Para probar otro tema, ejecutar `./build/desktop-debug/pocket-lofi --theme game-boy`. El ID corresponde al nombre del archivo JSON sin extensión. Un ID ausente o una paleta inválida usa Amber. `--version` mantiene el diagnóstico sin abrir la ventana.

`--perform-dev` abre Perform para escritorio. J/I/K/L disparan los cuatro pads del grupo visible (roles Y/X/B/A). Las teclas 1–4 seleccionan grupos de cuatro pads. En Perform, arriba/abajo, Shift+izquierda/derecha o los botones A–D cambian de banco (con el mando, solo Select+izquierda/derecha: Select+arriba/abajo ya no cambian de banco). **Shift+↑** (Select+arriba) guarda los últimos 30 s del master en el pad seleccionado como `samples/SKIP-NNN.wav` (skip-back, [ADR-036](docs/decisions/ADR-036.md)). **Shift+↓** (Select+abajo) recorre ROLL OFF, 1/8, 1/16 y 1/32: mientras está activo, un pad mantenido se repite en esa división y la cabecera muestra `ROLL` ([ADR-037](docs/decisions/ADR-037.md)). Una pulsación corta fija el grupo. Al mantener una tecla de grupo o usarla junto con un pad, se vuelve al grupo previo al soltarla. Las flechas izquierda y derecha o un clic en la cuadrícula seleccionan un pad para ver su forma de onda sin dispararlo. Haz clic en las pestañas inferiores o usa Tab y Shift+Tab para recorrer las ocho pantallas. Esc vuelve a Perform y, desde allí, cierra la ventana. Chop está conectado al motor; las demás pantallas nuevas muestran su diseño y quedan pendientes de conectar. Para asignar un WAV local a A01 al arrancar:

```sh
./build/desktop-release/pocket-lofi --perform-dev --wav "ruta/al/clip.wav"
```

También se puede repetir `--pad ID FILE` para asignar WAV independientes a A01–D16. `--theme ID` selecciona una de las ocho paletas en Perform. `--wav FILE` equivale a `--pad A01 FILE`. Cada pad sin asignación usa el clip sintético. Cada pad tiene una voz one-shot y el prototipo conserva las voces activas al cambiar de grupo o banco. Repetir un pad reinicia su clip. Los pads se mezclan a −6 dB por voz y la salida queda acotada a ±1. Se admite WAV RIFF PCM16 o PCM24 (también `WAVE_FORMAT_EXTENSIBLE`) mono o estéreo de hasta 30 segundos y entre 8 y 192 kHz (ADR-035, ADR-036). El archivo puede ocupar hasta 12 MiB y el clip convertido hasta 12 MiB; por encima de 96 kHz el máximo baja a unos 16 s, y un PCM24 estéreo a 96 kHz llega a unos 21 s. Float, 8 y 32 bit se rechazan. La carga y conversión ocurren antes de activar el dispositivo. Si se rechaza el archivo, el proceso termina con un diagnóstico en stderr. Las asignaciones se pueden guardar desde Projects. Perform solicita 128 frames de audio. Si la apertura falla, prueba 256 y 512. `--audio-frames 128|256|512|1024` pide primero otro tamaño y conserva los demás como respaldo; no se combina con `--save-kit`. La pantalla indica el bloque negociado por SDL.

Usar el mismo flujo con `desktop-release` o `desktop-sanitizers`. El preset de sanitizers activa ASan y UBSan con Clang o GCC compatibles. Los tres presets usan Unix Makefiles.

### Carpeta de datos

Perform crea `samples/` y `kits/` bajo su carpeta de datos. El selector y FILE empiezan en `samples/`, permiten subcarpetas y se quedan dentro de esa biblioteca. La lista se actualiza cada vez que se abre el selector. Para importar un WAV nuevo, colócalo allí. Projects guarda y reabre los kits desde `kits/`.

El escritorio usa la carpeta de preferencias de SDL por defecto. Para la prueba de esta sesión se prepararon 16 WAV sintéticos en `userdata/desktop-test/samples/`:

```sh
./build/desktop-release/pocket-lofi --perform-dev --data-root userdata/desktop-test --theme dusty-jazz
```

En la consola, el futuro lanzador deberá pasar `--data-root` con la carpeta de datos PocketLoFi elegida en la tarjeta. La ruta concreta de montaje se fija al validar el firmware.

### Importar, guardar y abrir desde la ventana

1. Selecciona el pad en Perform y abre el selector **SELECT WAV** con **Shift+2**, equivalente a **Select+L2** con un mando reconocido por SDL. El selector muestra el pad de destino y lista WAV y carpetas. La pestaña FILE sigue disponible para la navegación general. Usa la cruceta y **A** para abrir una carpeta o asignar un WAV, y **B** para volver. En teclado, usa flechas, Enter y K. También puedes clicar una fila o arrastrar un WAV de `samples/` desde Finder sobre Perform.
2. En Projects, usa **F1 NAME** para escribir un nombre y **Enter** para confirmarlo. Usa **F2 SAVE** para copiar los WAV y guardar la asignación.
3. Selecciona el kit de la lista de Projects con clic o Enter. La ventana vuelve a Perform al terminar de cargarlo. Los kits guardados siguen disponibles al reiniciar.

FILE y Projects admiten flechas y rueda para recorrer su lista. F5 actualiza la carpeta. Un nombre de kit admite letras, números, espacios interiores, guion y guion bajo. Se guarda en `kits/` de la carpeta de datos; cada destino nuevo conserva su generación y un nombre existente se rechaza.

### Guardar y abrir un kit por terminal

Estos comandos de desarrollo permiten rutas explícitas. Con `--data-root`, los WAV de inicio deben estar en `samples/` y el kit de inicio en `kits/`.

```sh
./build/desktop-release/pocket-lofi --perform-dev --pad A01 kick.wav --pad A16 texture.wav --save-kit mi-kit
./build/desktop-release/pocket-lofi --perform-dev --kit mi-kit --theme dusty-jazz
```

El guardado copia los WAV originales a una carpeta nueva. El destino debe tener un directorio padre existente. Al abrir un kit, `--pad ID FILE` permite sustituir un pad para esa sesión. Para conservar la variante, guárdala en otra carpeta con `--save-kit`.

### Cortar una región en Chop

1. En Perform, selecciona un pad con WAV y abre Chop con **Shift+I**, equivalente a **Select+X**. La onda completa muestra el inicio y el fin con líneas discontinuas y el cursor en rojo.
2. Mueve el cursor con izquierda/derecha o clicando la onda.
3. **I** (X) marca el inicio y, en la siguiente pulsación, el fin. **1** (L1) y **3** (R1) marcan directamente inicio o fin.
4. Arriba/abajo eligen el parámetro marcado con `>`: STEP, PITCH, REV, LOOP, GATE, CHOKE, PRF, SLICES, ZOOM, MODE, KEYS o TAG. **2** (L2) y **4** (R2) cambian su valor:
   - STEP pasa entre 100 ms, 10 ms, 1 ms y un frame.
   - PITCH cambia un semitono, hasta ±24. Es varispeed: +12 suena una octava arriba y dura la mitad.
   - REV invierte la región y LOOP la repite.
   - GATE hace que el pad suene solo mientras se mantiene pulsado.
   - CHOKE (OFF, 1–16) agrupa pads: al disparar uno se apagan los demás de su grupo, como un hi-hat abierto y otro cerrado.
   - SLICES (1–16) divide la región en partes iguales, dibujadas con líneas discontinuas. A preescucha el corte bajo el cursor e Y los asigna a pads consecutivos.
   - ZOOM (1×–16×) amplía la onda alrededor del cursor para ajustar con precisión.
   - MODE decide los cortes: EQUAL (SLICES iguales), 1/4, 1/8 o 1/16 (una nota al BPM del patrón editado en SEQ, hasta 16) o HITS (el inicio más los ataques detectados, hasta 16).
   - KEYS (OFF, CHROM, MAJOR, MINOR, DORIAN, PENTA) asigna la región entera a 16 pads seguidos en esa escala.
   - TAG (OFF, 1–6) da al pad una franja de color en Perform, con la paleta del tema ([ADR-038](docs/decisions/ADR-038.md), [ADR-039](docs/decisions/ADR-039.md)).

   **Shift+↑/↓** (Select+arriba/abajo) deshacen y rehacen los cambios de Chop.
5. **L** (A) preescucha la región con su pitch y su modo; **K** (B) la detiene, también si está en loop.
6. **J** (Y) elige el pad destino. Las flechas cambian de pad o de banco, **L** o **J** confirman y **K** cancela. El destino comparte el WAV del origen y reproduce solo la región con su pitch. Ningún archivo se copia ni se modifica. Si eliges el propio pad de origen, se actualizan su región, su pitch y su modo. En Perform, un pad en loop sin gate se detiene al pulsarlo otra vez. **Mantener Espacio** (Start en la consola) 0,5 s detiene todas las voces con un fundido corto (pánico).

Chop sigue abierto para cortar otra región. **Shift+J** (Select+Y) o Esc vuelven a Perform. Para tocar una melodía, corta una vez y asigna la región a varios pads con distinto pitch. Projects guarda y reabre los pads de Chop con sus regiones y su pitch, y cada WAV se guarda una sola vez. Se usa el kit v2 de [ADR-019](docs/decisions/ADR-019.md), el v3 de [ADR-020](docs/decisions/ADR-020.md) cuando hay pitch o el v4 de [ADR-021](docs/decisions/ADR-021.md) cuando hay reverse o loop, o el v5 de [ADR-022](docs/decisions/ADR-022.md) cuando hay gate o choke. Los kits sin Chop, pitch ni modos conservan el formato anterior.

### Secuenciar un patrón en SEQ

1. Abre SEQ con **Shift+K** (Select+B). Cada fila es un pad del banco activo y cada columna una semicorchea.
2. Mueve el cursor con las flechas. **L** (A) pone un paso, **K** (B) lo quita y **J** (Y) preescucha el pad.
3. **I** (X) edita el BPM (30–300) y, con otra pulsación, el swing (50–75 %); las flechas cambian el valor y **K** termina.
4. **Espacio** corto (Start) reproduce o detiene; el cabezal marca el paso que suena. Mantenerlo medio segundo sigue siendo el pánico.

5. **1/3** (L1/R1) cambian de compás y **2/4** (L2/R2) bajan o suben la velocity del golpe; la celda se llena según la velocity. En I/X, después de Q, **BARS** fija de 1 a 4 compases.
6. **Shift+Espacio** (Select+Start) arma REC. Con REC armado y el transporte sonando, los pads que toques en Perform se graban en el patrón, cuantizados según **Q** (en I/X, después del swing). Con Q por debajo de 100 se conserva parte del adelanto o retraso como microtiming.
7. En I/X, después de BARS, **NUDGE** adelanta o retrasa los golpes de la celda: izquierda/derecha ±5 ticks, arriba/abajo ±1, hasta ±119.
8. Después de NUDGE, **PTN** elige uno de los 16 patrones. Parado, el elegido es el que suena al dar play; sonando, entra al empezar el compás siguiente (la cabecera muestra `PTN01>02` mientras espera).

9. Después de PTN, **COPY** copia el patrón completo. Pulsa **L** (A), elige destino con las flechas y confirma con **L**. Si el destino tiene golpes, confirma de nuevo. **K** (B) cancela.
10. Después de COPY, **CLEAR** elimina todos los golpes del patrón seleccionado. Pulsa **L** (A) para abrir la confirmación y otra vez para vaciarlo, o **K** (B) para cancelar. Si la ranura que quieres modificar está sonando o en cola, para el transporte primero.
11. Después de CLEAR, **RECALL** recupera lo que tocaste sin REC: **L** (A) inserta en el patrón editado los golpes de su última pasada con el transporte en marcha (no en SONG), cuantizados con **Q** y sin duplicar los existentes ([ADR-036](docs/decisions/ADR-036.md)).

Al guardar un kit desde Projects, se conservan los patrones con golpes. Al reabrir, una ranura vacía usa los valores por defecto. Durante la sesión, CLEAR conserva el BPM, el swing y los compases.

### Reproducir una cadena en SONG

En SEQ, abre SONG con **F1** o pulsa **J** (Y) mientras editas PTN. Arriba/abajo eligen una entrada, izquierda/derecha cambian su patrón, **L** (A) añade y **I** (X) abre la confirmación para borrar. **K** (B) cancela o vuelve a SEQ.

**Espacio** corto (Start) en SONG inicia la cadena desde su primera entrada. Cada entrada dura una vuelta completa y la lista se repite. Start detiene la cadena desde cualquier pantalla. Mientras suena, REC se suspende y las ediciones quedan para la siguiente reproducción. Projects, `--kit` y `--save-kit` guardan y reabren la cadena con el kit según [ADR-028](docs/decisions/ADR-028.md); abrir otro kit sustituye la cadena por la suya, o la vacía si el kit no tiene. Al reabrir, una entrada que apunta a un patrón vacío suena como un compás en silencio.

### Vistas secundarias

Usa los botones situados encima de la barra de pestañas o sus atajos F1–F3. Chop abre Sound Profile, Seq abre Song y Groove, FX abre Presets, File abre Record, Projects abre el teclado virtual y Settings abre System, MIDI y Power. Esc vuelve a la pantalla anterior. En Record, **L** (A) graba hasta 5 s del master, **I** (X) guarda el skip-back de 30 s y **J** (Y) aplana el pad seleccionado tal como suena en `samples/FLAT-NNN.wav`. El [manual](docs/user-guide/MANUAL.es.md) describe también los modos DJFX TAPE STOP, HALF TIME y RPT, el sidechain de MIX y el monitor AUDIO LOAD / MEMORY de System.

Los [mockups editables](design/README.es.md) están organizados por tema en `design/mockups/`.

### Consola, pruebas E2E y demos

- [Port de PortMaster para muOS](packaging/portmaster/README.es.md): build aarch64, instalación y primera prueba en la RG35XX Pro.
- [Pruebas de extremo a extremo](tests/e2e/README.es.md): la app real con teclas o mando virtual guionizados y audio a disco.
- [Demos de beat por mando](docs/user-guide/BEAT_DEMOS.es.md): BEAT, JAZZ y DUSTY (samples CC0 de VCSL con cadena lofi).
- [Análisis del Design Kit v7](docs/research/DESIGN_KIT_V7.md).

## Diagnóstico de controles

Abre el diagnóstico desde la terminal. Cuando SDL enumera un mando, la pantalla muestra conexión, nombre, GUID, botones crudos, acciones activas y valores de ambos sticks. La terminal conserva las transiciones de botones y acciones. Si SDL solo expone el mando como joystick crudo, el diagnóstico muestra esos datos y el teclado sigue disponible.

```sh
./build/desktop-debug/pocket-lofi
./build/desktop-debug/pocket-lofi --anbernic-dev
./build/desktop-debug/pocket-lofi --perform-dev
```

`--anbernic-dev` usa el perfil nativo y una ventana fija de 640 × 480 sin solicitar HiDPI. Conserva el lienzo de 320 × 240 y permite usar el mando o el teclado. El modo reproduce las dimensiones y acciones del diagnóstico y deja la validación de firmware, mapeo y rendimiento para la consola.

En el diagnóstico, J/I/K/L corresponden a norte/oeste/sur/este, 1–4 a L1/L2/R1/R2, Shift a Select, Espacio a Start y Esc a Menu. Las flechas controlan la cruceta. WASD y TFGH simulan los sticks. Pulsa P para reproducir un tono de prueba estéreo y V para el WAV PCM16 sintético; la pantalla muestra el formato SDL negociado. Para cambiar la zona muerta o el umbral de pulsación larga, edita los campos `deadzonePercent` y `holdMilliseconds` del perfil correspondiente en `config/devices` y recompila. El diagnóstico clasifica la duración al soltar. Mantener dos controles activa ambas acciones por separado.

Pocket Lo-Fi recuerda la última posición de su ventana. Si es la primera vez que se guarda o la pantalla anterior ya no está disponible, usa la esquina superior derecha cuando hay espacio.

# Pocket Lo-Fi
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

`--perform-dev` abre Perform para escritorio. J/I/K/L disparan los cuatro pads del grupo visible (roles Y/X/B/A). Las teclas 1–4 seleccionan grupos de cuatro pads. En Perform, arriba/abajo, Shift+izquierda/derecha o los botones A–D cambian de banco. Una pulsación corta fija el grupo. Al mantener una tecla de grupo o usarla junto con un pad, se vuelve al grupo previo al soltarla. Las flechas izquierda y derecha o un clic en la cuadrícula seleccionan un pad para ver su forma de onda sin dispararlo. Haz clic en las pestañas inferiores o usa Tab y Shift+Tab para recorrer las ocho pantallas. Esc vuelve a Perform y, desde allí, cierra la ventana. Las pantallas nuevas muestran su diseño y quedan pendientes de conectar a los motores. Para asignar un WAV local a A01 al arrancar:

```sh
./build/desktop-release/pocket-lofi --perform-dev --wav "ruta/al/clip.wav"
```

También se puede repetir `--pad ID FILE` para asignar WAV independientes a A01–D16. `--theme ID` selecciona una de las ocho paletas en Perform. `--wav FILE` equivale a `--pad A01 FILE`. Cada pad sin asignación usa el clip sintético. Cada pad tiene una voz one-shot y el prototipo conserva las voces activas al cambiar de grupo o banco. Repetir un pad reinicia su clip. Los pads se mezclan a −6 dB por voz y la salida queda acotada a ±1. Se admite WAV RIFF PCM16 mono o estéreo de hasta 1 MiB, 10 segundos y entre 8 y 192 kHz, sujeto al límite de conversión. La carga y conversión ocurren antes de activar el dispositivo. Si se rechaza el archivo, el proceso termina con un diagnóstico en stderr. Las asignaciones se pueden guardar desde Projects. Perform solicita 128 frames de audio. Si la apertura falla, prueba 256 y 512. La pantalla indica el bloque negociado por SDL.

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

### Vistas secundarias

Usa los botones situados encima de la barra de pestañas o sus atajos F1–F3. Chop abre Sound Profile, Seq abre Song y Groove, FX abre Presets, File abre Record, Projects abre el teclado virtual y Settings abre System, MIDI y Power. Esc vuelve a la pantalla anterior.

Los [mockups editables](design/README.md) están organizados por tema en `design/mockups/`.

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

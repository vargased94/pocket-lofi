# Port de PortMaster para muOS (RG35XX Pro)

*[English](README.md) · Español*

Paquete `pocketlofi.zip` para PortMaster. Objetivo: muOS 2606.0 Andromeda (kernel 4.9.170, aarch64), según las capturas de la consola. Estado: **compilado y probado en Linux arm64; pendiente de la primera ejecución en la consola**.

## Qué contiene

```
Pocket Lo-Fi.sh                 lanzador (convenciones de PortMaster)
Pocket Lo-Fi Ensayo.sh          ensayo automático con informe (CON-06), si se empaquetó
pocketlofi/
  pocket-lofi.aarch64           binario nativo
  port.json  gameinfo.xml  README.md  screenshot.png
  licenses/                     MIT, DejaVu, SDL2 (zlib), libstdc++
  userdata/samples/             cuatro WAV de prueba sintéticos y originales
  userdata/kits/                kits guardados desde Projects
  userdata/exports/             beats exportados a WAV (R1) y paquetes .plkit (L1)
  userdata/imports/             paquetes .plkit para importar (PKG en Projects)
  tools/perf-bench.aarch64      medición del coste de render (PF-01), por SSH
  tools/pocket-lofi-e2e.aarch64 arnés que ejecuta el ensayo automático (CON-06)
  ensayo/                       guion SATIE (modo console), samples y PROVENANCE.txt
  ensayos/FECHA-HORA/           resultados de cada ensayo (se crea al ejecutarlo)
```

El binario solo necesita `libSDL2-2.0.so.0` del sistema (SDL ≥ 2.0.14) y glibc ≥ 2.17. libstdc++ y libgcc van enlazadas de forma estática. Se usa la SDL2 de muOS, que incluye sus parches para Mali; no se empaqueta otra.

El lanzador no usa `gptokeyb`: la app lee el mando con SDL GameController (`SDL_GAMECONTROLLERCONFIG` de PortMaster), y la salida Select+Start de gptokeyb chocaría con Select+Start (armar REC). **Menu** vuelve atrás y, desde Perform, cierra la app.

## Instalar en la consola

1. Copia `pocketlofi.zip` a `/mnt/mmc/MUOS/PortMaster/autoinstall/` en la tarjeta SD.
2. Abre PortMaster en muOS; instala los zips de `autoinstall` al arrancar.
3. Lanza **Pocket Lo-Fi** desde Ports.

Si autoinstall no funciona: el lanzador va en `/mnt/mmc/ROMS/Ports/` y la carpeta `pocketlofi` en la carpeta de ports de muOS. Comprueba las rutas en tu versión de muOS. Para añadir tus propios WAV, cópialos en `ports/pocketlofi/userdata/samples/`.

## Primera prueba en la consola

`ports/pocketlofi/log.txt` guarda firmware, kernel, glibc, formato de audio negociado (por ejemplo `AUDIO 48000Hz F32 2ch 128f`) y resolución. Conservarlo: es la evidencia de S0-01/S0-07.

Lista corta:

1. Arranca en Perform, 640 × 480, sin parpadeo ni recorte.
2. Y X B A suenan (kick, snare, hat, keys tras asignarlos con Select+L2); L1 L2 R1 R2 cambian de grupo.
3. Select+B abre SEQ; A pone pasos; Start reproduce sin cortes ni crujidos.
4. Projects (Select+R1): Y nombre, A letra, Start confirma, X guarda; reinicia la app y abre el kit con A.
5. Menu vuelve atrás y cierra desde Perform.
6. Select+A abre FX: VINYL, TAPE, DELAY y VERB cambian el sonido sin crujidos; guarda el kit, reinicia y comprueba que los FX vuelven al abrirlo.
7. Select+L1 abre MIX: baja el volumen de un pad, panéalo y prueba A (mute) y X (solo); guarda, reinicia y comprueba que la mezcla vuelve.
8. En Projects, con nombre puesto, R1 exporta el beat a `ports/pocketlofi/userdata/exports/NOMBRE.wav`; cópialo a un ordenador y escúchalo.

**Bloque de audio y gobernador de CPU.** `Pocket Lo-Fi.sh` arranca con `AUDIO_FRAMES=256` (5,3 ms a 48 kHz) y `CPU_GOVERNOR=performance`. En la RG35XX Pro, 128 frames o el gobernador por defecto `schedutil` hacían que el callback de audio no llegara a tiempo; 256 frames con `performance` corrieron sin underruns (CON-08). El lanzador guarda el gobernador de cada núcleo, pone `performance` solo donde el sistema lo permite y devuelve el anterior al salir de la app; `log.txt` muestra la línea `CPU governor`. Deja `CPU_GOVERNOR=` vacío para respetar la elección del firmware. En muOS también puedes elegir el gobernador por lanzador (Select sobre él → Content Options → Governor).

**Botones A y B.** En muOS el mapeo SDL de la RG35XX Pro sigue las letras impresas, así que los lanzadores pasan `FACE_BUTTONS=labels` ([ADR-040](../../docs/decisions/ADR-040.md)): el botón con la A impresa (derecha) es la A de la app y el de la B (abajo) es la B. Si en otro dispositivo A y B quedan al revés, cámbialo a `FACE_BUTTONS=positions`. `log.txt` muestra la línea `INPUT face=`.

**Si el audio cruje**, edita `Pocket Lo-Fi.sh` en la SD y cambia `AUDIO_FRAMES=256` por `512`. Valores admitidos: 128, 256, 512 y 1024; otro valor impide arrancar y `log.txt` muestra la línea de uso. Bloques mayores suman latencia: 512 frames son 10,7 ms a 48 kHz. La línea `AUDIO … f` del log confirma el bloque negociado.

## Ensayo automático (CON-06)

**Pocket Lo-Fi Ensayo** aparece en Ports junto a la app. Reproduce sola la sesión SATIE v2 en unos 8 minutos:
- carga la batería y los dos sampleos de Satie (PCM24) y los chopea en Chop, con KEYS, HITS y TAG;
- aplana B04 y programa tres patrones; en PTN02 entra una melodía tocada en vivo con RECALL;
- aplica FX, mezcla y ducking por sidechain;
- toca la SONG con HALF TIME, ROLL y TAPE STOP, guarda los últimos 30 s con skip-back y muestra SYSTEM;
- guarda el kit y termina con 40 golpes de pad para medir latencia. Después se cierra sola.

- **No toques los controles mientras corre.** El arnés envía los eventos en nombre del mando integrado, así que una pulsación real se mezclaría con el guion.
- Cada ejecución crea `ports/pocketlofi/ensayos/FECHA-HORA/` con:
  - `informe.txt`: cada paso y nota del guion, cada página y mensaje de estado, una línea `SEC` por segundo (carga del callback de audio p50/p99/máximo en % del plazo del bloque, bloques fuera de plazo y arranques tardíos, frames y coste de dibujo, memoria), las líneas `LATENCY` de los golpes de pad y un `SUMMARY` final.
  - `log.txt`: firmware, kernel, glibc, CPU y gobernador de frecuencia, y la salida del programa.
  - `screenshots/` (capturas BMP de cada página) y `kits/SATIE` (el kit que hizo la sesión).
- Para analizarlo, copia esa carpeta (o al menos `informe.txt` y `log.txt`) al ordenador y ejecuta `python3 tools/analyze_report.py CARPETA --html analisis.html`. Da el veredicto frente a S0-08 (PASA, FALLA o INCOMPLETO), ubica cada bloque fuera de plazo con su página y la última acción, y genera gráficas por segundo de carga, arranques tardíos, coste de dibujo y memoria.
- `AUDIO_FRAMES` y `CPU_GOVERNOR` del lanzador del ensayo funcionan igual que en `Pocket Lo-Fi.sh`.

Qué mide y qué no:

- La latencia `observed_upper_ms` va del evento de entrada que procesa la app al bloque de audio que lo reproduce. Es una cota superior de esa parte. **No incluye** el sondeo del mando ni el buffer del dispositivo: el resumen da `block_ms` (un bloque) y el driver puede retener más. La latencia acústica real se mide aparte ([measure_latency.py](../../tools/measure_latency.py)).
- La carga del callback es el tiempo de render de cada bloque frente a su plazo. Objetivo de S0-08: p99 < 50 % y ningún bloque fuera de plazo. Este ensayo dura unos 8 minutos y no sustituye la prueba de 30 minutos de S0-08.
- Si SDL de la consola no acepta eventos inyectados, el informe lo muestra: líneas `STEP` sin `PAGE`/`STATUS` posteriores. En ese caso queda pendiente decidir otra vía.

La aceptación completa de la 1.0 está en [ACCEPTANCE_1_0](../../docs/user-guide/ACCEPTANCE_1_0.es.md) y el uso en el [manual](../../docs/user-guide/MANUAL.es.md).

Anotar cualquier botón que no responda o que haga otra cosa (el mapeo físico no se ha validado), crujidos de audio y el contenido de `log.txt`.

## Reconstruir

En una máquina Linux arm64 con glibc 2.31 (Debian 11). En esta Mac se usa OrbStack:

```sh
orb create --arch arm64 debian:bullseye plf-build
```

Dependencias en la máquina (Debian 11 está en `archive.debian.org`): `build-essential`, `cmake` de bullseye-backports (3.25), `zip`, `python3`, `librsvg2-bin`, `binutils`. SDL2 2.32.10 se compila desde el código oficial (sha256 `5f5993c530f084535c65a6879e9b26ad441169b3e25d789d83287040a9ca5165`, igual en libsdl.org y en GitHub) e instala en `/opt/sdl2`, solo para enlazar. `setup-build-machine.sh` lo hace todo y verifica el sha256. Después, desde la raíz del repositorio:

```sh
orb -m plf-build -u root packaging/portmaster/setup-build-machine.sh
orb -m plf-build -u root packaging/portmaster/build-port.sh
```

El script compila en `build/muos-aarch64`, ejecuta CTest en aarch64 y deja `build/portmaster/pocketlofi.zip` con su `.sha256`. Falla si el binario pide un glibc mayor que 2.17: `src/core/glibc_compat.hpp` fija `pow`, `exp` y `powf` (usadas por los FX) a la versión base de aarch64.

Si `brew install --cask orbstack` falla en el paso `brew-postflight` (macOS lo terminó con KILL en esta Mac el 2026-12-01), instalar OrbStack a mano desde orbstack.dev y abrirlo una vez.

## Fuentes

- [PortMaster: empaquetado](https://portmaster.games/contribute/porting/packaging/) y [entornos de compilación](https://portmaster.games/contribute/porting/build-environments/)
- [PortMaster Wiki: instalar ports](https://jantrueno.github.io/PortMaster-Wiki/installation/installing-ports) y [FAQ](https://portmaster.games/faq)
- [muOS y PortMaster](https://muos.dev/help/portmaster)

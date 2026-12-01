# Port de PortMaster para muOS (RG35XX Pro)

Paquete `pocketlofi.zip` para PortMaster. Objetivo: muOS 2606.0 Andromeda (kernel 4.9.170, aarch64), según las capturas de la consola. Estado: **compilado y probado en Linux arm64; pendiente de la primera ejecución en la consola**.

## Qué contiene

```
Pocket Lo-Fi.sh                 lanzador (convenciones de PortMaster)
pocketlofi/
  pocket-lofi.aarch64           binario nativo
  port.json  gameinfo.xml  README.md  screenshot.png
  licenses/                     MIT, DejaVu, SDL2 (zlib), libstdc++
  userdata/samples/             cuatro WAV de prueba sintéticos y originales
  userdata/kits/                kits guardados desde Projects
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

**Si el audio cruje**, edita `Pocket Lo-Fi.sh` en la SD y cambia `AUDIO_FRAMES=128` por `256` (o `512`). Valores admitidos: 128, 256, 512 y 1024; otro valor impide arrancar y `log.txt` muestra la línea de uso. Bloques mayores suman latencia: 512 frames son 10,7 ms a 48 kHz. La línea `AUDIO … f` del log confirma el bloque negociado.

Anotar cualquier botón que no responda o que haga otra cosa (el mapeo físico no se ha validado), crujidos de audio y el contenido de `log.txt`.

## Reconstruir

En una máquina Linux arm64 con glibc 2.31 (Debian 11). En esta Mac se usa OrbStack:

```sh
orb create --arch arm64 debian:bullseye plf-build
```

Dependencias en la máquina (Debian 11 está en `archive.debian.org`): `build-essential`, `cmake` de bullseye-backports (3.25), `zip`, `python3`, `librsvg2-bin`, `binutils`. SDL2 2.32.10 se compila desde el código oficial (sha256 `5f5993c530f084535c65a6879e9b26ad441169b3e25d789d83287040a9ca5165`, igual en libsdl.org y en GitHub) e instala en `/opt/sdl2`, solo para enlazar. Después, desde la raíz del repositorio:

```sh
orb -m plf-build -u root packaging/portmaster/build-port.sh
```

El script compila en `build/muos-aarch64`, ejecuta CTest en aarch64 y deja `build/portmaster/pocketlofi.zip` con su `.sha256`.

## Fuentes

- [PortMaster: empaquetado](https://portmaster.games/contribute/porting/packaging/) y [entornos de compilación](https://portmaster.games/contribute/porting/build-environments/)
- [PortMaster Wiki: instalar ports](https://jantrueno.github.io/PortMaster-Wiki/installation/installing-ports) y [FAQ](https://portmaster.games/faq)
- [muOS y PortMaster](https://muos.dev/help/portmaster)

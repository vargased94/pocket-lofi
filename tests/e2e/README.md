# Pruebas de extremo a extremo

`pocket-lofi-e2e` ejecuta la ventana real de Perform y le envía teclas desde un guion en otro hilo con `SDL_PushEvent`. No modifica el código de la ventana. Con `SDL_VIDEODRIVER=dummy` no abre ventana, y con `SDL_AUDIODRIVER=disk` escribe la salida de audio en `SDL_DISKAUDIOFILE` (float32 estéreo, 48 kHz, en tiempo real).

No forma parte de CTest: los escenarios duran segundos y dependen del reloj real. Se usa para verificar flujos completos antes de una prueba física.

## Formato del guion

Una orden por línea; las líneas vacías y las que empiezan por `#` se ignoran.

| Orden | Efecto |
|---|---|
| `wait MS` | espera |
| `tap TECLA [shift]` | pulsa y suelta (30 ms) |
| `hold TECLA MS [shift]` | mantiene la tecla |
| `repeat N TECLA [shift]` | N pulsaciones |
| `quit` | cierra la ventana |
| `btn BOTON [MS]` | pulsa un botón del mando virtual SDL (80 ms por defecto) |
| `sel BOTON` | Select mantenido alrededor de BOTON |
| `gwait MS` | espera (igual que `wait`) |

Los botones del mando usan las etiquetas de la app: `a` (este), `b` (sur), `x` (oeste), `y` (norte), `l1`, `r1`, `l2`/`r2` (gatillos como ejes), `up`, `down`, `left`, `right`, `select`, `start` y `menu`. Si el guion usa el mando, se conecta un mando virtual SDL tras el arranque y la ventana recibe los mismos eventos que de un mando físico.

`TECLA` es un nombre de scancode SDL: `J`, `Left`, `Space`, `Return`, `F1`, `Tab`…

## Uso

```sh
cmake --build --preset desktop-release --target pocket-lofi-e2e
mkdir -p /tmp/plf/samples   # copiar aquí kick.wav, snare.wav, hat.wav y keys.wav
SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=disk SDL_DISKAUDIOFILE=/tmp/plf/out.raw \
  ./build/desktop-release/pocket-lofi-e2e tests/e2e/scenarios/song-save.txt --data-root /tmp/plf \
  --pad A01 /tmp/plf/samples/kick.wav --pad A02 /tmp/plf/samples/snare.wav \
  --pad A03 /tmp/plf/samples/hat.wav --pad A04 /tmp/plf/samples/keys.wav
python3 -I tools/e2e_onsets.py /tmp/plf/out.raw
```

`tools/e2e_onsets.py` informa NaN/Inf o recortes, diferencias entre canales y los frames de cada ataque. `tools/e2e_fuzz.py SEMILLA N` genera N teclas aleatorias (sin Esc) para ejecutarlas con el preset `desktop-sanitizers`.

## Escenarios

| Archivo | Comprueba |
|---|---|
| `song-save.txt` | PTN01 y PTN02 en SEQ, cadena PTN01→PTN02→PTN01 en SONG, reproducción y guardado como `AA` |
| `song-reopen.txt` | Abrir `AA` en otro proceso y reproducir SONG; después abrir un kit `BB` sin cadena (creado antes con `pocket-lofi --perform-dev --pad A01 kick.wav --save-kit /tmp/plf/kits/BB`) y comprobar silencio |
| `seq-edit.txt` | BPM, swing, compases, velocity, NUDGE, COPY con reemplazo cancelado y CLEAR; guardado como `AAA` |
| `ptn-live-switch.txt` | Con `--kit AAA`: recorrer PTN03→PTN04 en vivo y volver a PTN02 antes de la barra |
| `rec-overdub.txt` | REC armado, golpes en Perform con Q 100 % y segunda vuelta sin duplicados |
| `gamepad-save.txt` | Solo mando: pads, SEQ, SONG, nombre y guardado en Projects |
| `gamepad-reopen.txt` | Solo mando: abrir el kit guardado en otro proceso y reproducir SONG |
| `gamepad-groups-import.txt` | Solo mando: Select+L2 importa un WAV; L2/R2 (ejes) cambian de grupo (`--pad A05 snare.wav`) |
| `gamepad-menu-quit.txt` | Menu vuelve desde SEQ y cierra desde Perform |

Los resultados esperados y los obtenidos están en HANDOFF.md.

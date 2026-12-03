# Pruebas de extremo a extremo

*[English](README.md) · Español*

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
| `down BOTON` / `up BOTON` | mantiene BOTON pulsado hasta `up`, también durante otros pasos del mando (por ejemplo X con DJFX mientras se pulsa Start) |
| `gwait MS` | espera (igual que `wait`) |

Los botones del mando usan las etiquetas de la app: `a` (este), `b` (sur), `x` (oeste), `y` (norte), `l1`, `r1`, `l2`/`r2` (gatillos como ejes), `up`, `down`, `left`, `right`, `select`, `start` y `menu`. Si el guion usa el mando, se conecta un mando virtual SDL tras el arranque y la ventana recibe los mismos eventos que de un mando físico.

`TECLA` es un nombre de scancode SDL: `J`, `Left`, `Space`, `Return`, `F1`, `Tab`…

El arnés acepta `--theme ID`; sin él usa el tema guardado en SETTINGS (o Amber), igual que la app.

Las líneas `# texto` del guion no hacen nada salvo quedar como `NOTE` en el informe.

### Informe de sesión (CON-06)

| Opción | Efecto |
|---|---|
| `--report FILE` | escribe un informe con marca de tiempo: comando, sistema, SDL, vídeo, audio negociado, mando, cada paso (`STEP`) y nota (`NOTE`), cada página (`PAGE`) y mensaje de estado (`STATUS`), una línea `SEC` por segundo y un `SUMMARY` al cerrar |
| `--latency-probe` | mide cada golpe de pad hecho en Perform, del evento al bloque de audio que lo toca (`LATENCY`, `LATENCY-SUMMARY`) |
| `--audio-frames N` | bloque de audio pedido: 128, 256, 512 o 1024 |
| `--face-buttons positions\|labels` | cómo nombra A y B el mapeo del mando ([ADR-040](../../docs/decisions/ADR-040.md)); `a` y `b` del guion siguen siendo la A y la B de la app en ambos modos |
| `--builtin-pad-test` | conecta un mando virtual antes de abrir la ventana, que lo toma como mando propio; el arnés debe enviar los eventos en su nombre, como en la consola |

Cada línea `SEC` tiene este formato: `audio blocks=375 p50=4% p99=6% max=8% over=0 late=0 | video frames=12 draw_avg=1.10ms draw_max=2.30ms | rss_kb=…`.
- Los percentiles y el máximo son el borde inferior de casillas del 1 % del plazo del bloque (`p50=4%` = entre 4 y 5 %).
- `over` cuenta bloques que tardaron más que su plazo.
- `late` cuenta bloques que empezaron más de 1,5 periodos después del anterior.

`tools/analyze_report.py INFORME|CARPETA [--log log.txt] [--html analisis.html]` lee el informe y, si está al lado, el `log.txt` del lanzador.
- **Veredicto.** Sale con 0 si pasa, 1 si falla un objetivo de S0-08 (p99 < 50 %, cero bloques fuera de plazo, estado 0 del guion, entrada entregada) y 2 si el informe está incompleto.
- **Avisos.** No hacen fallar: sesión de menos de 30 min, arranques tardíos > 0,1 %, frames de más de 16,7 ms, memoria creciente, latencia p95 > 10 ms y gobernador de CPU distinto de `performance` cuando hubo bloques fuera de plazo.
- **Pruebas.** `tools/test_analyze_report.py`, registrada en CTest como `tools.analyze_report` cuando hay Python 3.9 o posterior.
- `draw` es el coste de dibujar y presentar un frame en el hilo principal.

El callback solo actualiza contadores atómicos (`src/audio/callback_load.hpp`). El hilo principal los lee una vez por segundo y nunca escribe en el callback.

Si la ventana ya tiene un mando con mapeo abierto (el de la consola), escucha solo a ese mando. En ese caso el arnés envía `SDL_CONTROLLERBUTTON*`/`SDL_CONTROLLERAXISMOTION` con su identificador en vez de usar el mando virtual. La línea `INPUT mode=` del informe indica qué vía usó.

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
| `fx-master.txt` | Con `--pad A04 keys.wav`: el mismo pad seco, con BITS 6 (muestras en la rejilla de 1/32) y con GAIN +10 dB |
| `mix-channels.txt` | Con `--pad A01 kick.wav --pad A04 keys.wav`: A04 seco, a −12 dB y L50, en mute, y A01 en solo |
| `package-export.txt` / `package-import.txt` | Guardar `AA`, empaquetarlo con F4; copiado a `imports/`, Projects lo lista como PKG y lo importa como `AA-2` |
| `recovery.txt` / `recovery-open.txt` | Un paso en SEQ y 36 s de espera: `recovery/auto-N` lo guarda; un segundo proceso abre el AUTOSAVE |
| `pages.txt` | GROOVE aplica HEAVY (62 %) a PTN01; SYSTEM, MIDI y POWER muestran información en vivo (cuatro capturas) |
| `resample.txt` | Con `--pad A01 kick.wav`: A01 ruteado al bus A con FILTER 50, patrón sonando, RECORD captura ~2 s del master en `samples/REC-001.wav` asignado a A01 |
| `dj.txt` | Con `--pad A01 kick.wav`: patrón de negras sonando, DJFX STUT 1/16 mantenido con I (golpes cada 8 470 frames), carga de JAZZ ECHO y guardado en USER 1 |
| `profile.txt` | Con `--pad A04 keys.wav`: golpe seco, PRF VINTAGE asignado en Chop, golpe de nuevo; F12 captura Chop y SOUND PROFILE |
| `settings.txt` | SETTINGS: tema cambiado dos veces y REC OFFSET 10 ms; un segundo proceso sin `--theme` arranca con el tema guardado |
| `meter.txt` | Con `--pad A01 kick.wav --pad A04 keys.wav`: patrón sonando, medidor en MIX, GAIN +12 en FX (LIM), exportación con LUFS; F12 guarda capturas en `DATA/screenshots/` |
| `export-wav.txt` | Con `--pad A01 kick.wav --pad A04 keys.wav`: pasos en SEQ, DELAY 40, nombre `AA` y F3; deja `exports/AA.wav` con un compás más la cola |
| `mix-save.txt` | Con `--pad A01 kick.wav --pad A04 keys.wav`: A01 en mute, A04 a −12 dB, L50 y corte de 100 Hz, golpes y guardado como `AA` (kit v7 con `mixer` versión 2) |
| `mix-reopen.txt` | En otro proceso: abrir `AA` y repetir los golpes; debe coincidir muestra a muestra con `mix-save` |
| `fx-save.txt` | Con `--pad A04 keys.wav`: DELAY 40, VINYL 60, GAIN −3, golpe y guardado como `AA` (kit v6 con `fx`) |
| `fx-reopen.txt` | En otro proceso: abrir `AA` en Projects y repetir el golpe; debe coincidir muestra a muestra con `fx-save` |
| `fx-space.txt` | Con `--pad A01 kick.wav`: seco, con DELAY 50 a 300 ms, y con VERB 60 |
| `fx-dusty.txt` | Con `--pad A04 keys.wav`: seco, con VINYL 60 + TAPE 100 + WOW 100, y CRACKLE 100 sobre silencio |
| `sampler-features.txt` | Con `--pad A01 kick.wav --pad A04 keys.wav` (SMP-02, ADR-036 a 039): ROLL 1/16 con el transporte en marcha, SKIP-BACK a A03, RECALL a PTN01, TAG 3 en A04 desde Chop, aplanar A04 en RECORD, ducking de A04 (bus A, DUCK 100) con clave A01, DJFX TAPE STOP y el monitor de SYSTEM; siete capturas con F12 |

Los resultados esperados y los obtenidos están en HANDOFF.md.

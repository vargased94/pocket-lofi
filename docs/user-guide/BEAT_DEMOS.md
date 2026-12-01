# Demos de beat por mando

Tres sesiones completas hechas **solo con el mando virtual** sobre la app real (`pocket-lofi-e2e`, ver `tests/e2e/README.md`), primero ensayadas sin ventana y después ejecutadas en vivo en macOS con vídeo y audio reales el 2026-11-30. En cada caso el kit guardado en vivo fue idéntico, archivo por archivo, al del ensayo. El agente no oye: se midieron picos, recorte, NaN/Inf, canales y RMS por ventana; la valoración musical es del usuario.

| Demo | Sonidos | Música | Resultado guardado |
|---|---|---|---|
| BEAT | 4 WAV sintéticos de `tools/make_test_samples.py` | Beat 001 del Design Kit v7 (DR-001): 90 BPM, swing 56, 2 compases | `userdata/beat-demo/kits/BEAT` |
| JAZZ | 15 sonidos sintetizados (`tools/demo/synth_lofi_kit.py`) | Receta «Jazz Lo-Fi»: La menor, 78 BPM, swing 59; Am9–Dm9–G13–Cmaj9; DR-010 | `userdata/lofi-jazz/kits/JAZZ` (3 patrones, SONG) |
| DUSTY | 16 sonidos de VCSL (CC0) procesados con cadena lofi | Receta «Dusty Boom Bap» a 84 BPM, swing 58; Dm9–Gm9–C13–Fmaj9 | `userdata/vcsl/kits/DUSTY` (4 patrones, SONG) |

`userdata/` está fuera de git: los WAV y kits no se versionan.

## DUSTY (la demo principal)

**Fuente.** Versilian Community Sample Library, <https://github.com/sgossner/VCSL>, licencia CC0 1.0 confirmada en la API de GitHub y en su `LICENSE`. Se descargaron solo 17 WAV y la licencia (11 MB), listados con su SHA-1 de blob y el commit fijado en `tools/demo/vcsl-files.tsv`. `tools/demo/fetch_vcsl.sh` los vuelve a bajar y verifica cada archivo. Descarga autorizada por el usuario.

**Preparación** (`tools/demo/prep_vcsl.py`). Mono, 48 kHz, PCM16; recorte del silencio previo al ataque (las grabaciones de caja y hats traían ~9 ms) dejando 1 ms. Acordes y bajo por transposición varispeed desde la muestra más cercana del FM piano TX81Z (±2 semitonos como máximo). Cadena lofi original, sin código de terceros, inspirada en el flujo de remuestreo de un sampler:

- wow 0,25 % a 0,5 Hz y flutter 0,06 % a 6,3 Hz en el Rhodes;
- paso bajo de 2 polos (3,8 kHz Rhodes, 0,7 kHz bajo, 4,5–9,5 kHz batería);
- saturación `tanh` normalizada;
- 12 bits y retención a 24 kHz;
- pad de vinilo original (siseo filtrado y crujidos, semilla 404).

El procesado queda escrito en `PROVENANCE.txt` junto a los WAV. Pocket Lo-Fi aún no tiene FX en tiempo real: el efecto va dentro de los samples, no se activa ni desactiva en la app.

**Pads.** A01 kick (cajón −2 st + bombo de orquesta como sub), A02 snare, A03 rim, A04 hat, A05 open hat, A06 shaker, A07–A10 Dm9 · Gm9 · C13 · Fmaj9, A11–A15 bajo D · G · C · F · A, A16 vinilo.

**Patrones (4 compases, 84 BPM, swing 58).**

- PTN01 main: bombo 1·8·11 (compás 4: 1·11·14), caja 5·13 con NUDGE +8, ghost notes, rims, hats en corcheas con acentos 70/45, shaker en 4·8·12·16, acorde y bajo (raíz y quinta) por compás, vinilo.
- PTN03 break: COPY de PTN01 sin bombo, bajo ni hats en los compases 1–2.
- PTN02 intro: acordes, vinilo y shaker; bajo en los compases 3–4; subida de caja.
- PTN04 outro: acordes con velocity 80→50 y vinilo.
- SONG: PTN02 → PTN01 → PTN03 → PTN01 → PTN04, unos 57 s.

**Medición del ensayo.** Pico 0,81, ninguna muestra en ±1, sin NaN/Inf, canales idénticos. RMS por segundo: intro −30 a −39 dB, main −17 a −21, break −28 a −32.

## Reproducir

```sh
tools/demo/fetch_vcsl.sh userdata/vcsl/raw
python3 -I tools/demo/prep_vcsl.py userdata/vcsl/raw userdata/vcsl/samples
python3 -I tools/demo/session_dusty.py live > /tmp/dusty.txt
./build/desktop-release/pocket-lofi-e2e /tmp/dusty.txt --data-root userdata/vcsl
```

Sin ventana y con captura: añadir `SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=disk SDL_DISKAUDIOFILE=dusty.raw` y quitar `live`. Para escuchar el kit guardado:

```sh
./build/desktop-release/pocket-lofi --perform-dev --data-root userdata/vcsl --kit userdata/vcsl/kits/DUSTY --theme dusty-jazz
```

Shift+K abre SEQ; I seis veces llega a PTN; J abre SONG; Espacio reproduce.

JAZZ: `python3 -I tools/demo/synth_lofi_kit.py userdata/lofi-jazz/samples` y `tools/demo/session_jazz.py`. BEAT: `python3 -I tools/make_test_samples.py userdata/beat-demo/samples` y `tools/demo/session_beat001.py`.

## Lo que esto no prueba

Botones físicos, audio y rendimiento de la RG35XX Pro; escucha humana registrada con la rúbrica del kit; registros legales por WAV con la plantilla del kit (pendiente por decisión del usuario).

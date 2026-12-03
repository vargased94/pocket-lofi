# Demos de beat por mando

*[English](BEAT_DEMOS.md) · Español*

Cuatro sesiones completas hechas **solo con el mando virtual** sobre la app real (`pocket-lofi-e2e`, ver `tests/e2e/README.md`), primero ensayadas sin ventana y después ejecutadas en vivo en macOS con vídeo y audio reales el 2026-11-30. En cada caso el kit guardado en vivo fue idéntico, archivo por archivo, al del ensayo. El agente no oye: se midieron picos, recorte, NaN/Inf, canales y RMS por ventana; la valoración musical es del usuario.

| Demo | Sonidos | Música | Resultado guardado |
|---|---|---|---|
| BEAT | 4 WAV sintéticos de `tools/make_test_samples.py` | Beat 001 del Design Kit v7 (DR-001): 90 BPM, swing 56, 2 compases | `userdata/beat-demo/kits/BEAT` |
| JAZZ | 15 sonidos sintetizados (`tools/demo/synth_lofi_kit.py`) | Receta «Jazz Lo-Fi»: La menor, 78 BPM, swing 59; Am9–Dm9–G13–Cmaj9; DR-010 | `userdata/lofi-jazz/kits/JAZZ` (3 patrones, SONG) |
| DUSTY | 16 sonidos de VCSL (CC0) procesados con cadena lofi | Receta «Dusty Boom Bap» a 84 BPM, swing 58; Dm9–Gm9–C13–Fmaj9 | `userdata/vcsl/kits/DUSTY` (4 patrones, SONG) |
| SATIE | Gymnopédie No. 1 de Satie (dominio público) chopeada en la app y batería sintetizada | Flip lofi a 82 BPM, swing 56; Gmaj7–Dmaj7 a −3 semitonos; desde SMP-02 también KEYS, HITS, RECALL, ducking, DJFX, ROLL y skip-back | `userdata/satie/kits/SATIE` (3 patrones, SONG, FX y mezcla) |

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

## SATIE (digging, chopping y mezcla en la app, 2026-12-02)

A diferencia de las otras demos, aquí el sampleo se trocea **dentro de Pocket Lo-Fi**, y los FX y la ecualización también se hacen con la app.

**Digging.** Erik Satie, *Gymnopédie No. 1*, interpretada por Robin Alciatore (Musopen, c. 2008), en dominio público según [Wikimedia Commons](https://commons.wikimedia.org/wiki/File:Erik_Satie_-_gymnopedies_-_la_1_ere._lent_et_douloureux.ogg). `tools/demo/fetch_satie.sh` descarga el OGG (3 696 351 bytes) y verifica su SHA-1 con el valor que publica Commons. Descarga autorizada por el usuario.
- Un análisis de ataques y croma localizó la intro de 4 compases de 3/4 (bajo Sol + Gmaj7, bajo Re + Dmaj7, unos 2,45 s por compás, ≈ 73 BPM) y la melodía desde 12,8 s.

**Sampleo.** `tools/demo/prep_satie.sh` hace dos sampleos, porque cuando se hizo la demo la app aceptaba WAV de hasta 10 s. Desde ADR-035 admite 30 s, pero se conservan los dos para que el ensayo CON-06 siga siendo comparable:
- `satie-intro.wav`: 9,83 s.
- `satie-melody.wav`: 5,0 s.
- Ambos mono, 48 kHz, con pico a −1,5 dBFS. Eran PCM16; desde SATIE v2 son PCM24 (ADR-036).
- La batería (kick, snare, hat, open hat, rim) sale de `synth_lofi_kit.py`.

**Chops en Chop**, todos con PITCH −3 y perfil VINTAGE:

| Pad | Región |
|---|---|
| B02 | Gmaj7 (0,03–2,42 s del intro) |
| B03 | Dmaj7 (2,42–4,95 s) |
| B04 | frase de dos compases (0,01–4,96 s de la melodía) |
| B05–B10 | notas Fa#, La, Sol, Fa#, Do#, Si |

- Los cortes se colocaron sobre ataques medidos a ±5 ms.
- Con −3 semitonos de varispeed, cada compás de 3/4 de Satie dura casi un compás de 4/4 a 82 BPM, así que los chops quedan a tempo sin estirarse.

**Secuencia (82 BPM, swing 56, 4 compases):**
- PTN01 main: acordes y frase, bombo 1·8·11, caja 5·13 con NUDGE +6, ghost notes, hats en corcheas con acentos, open hat y rim.
- PTN02 flip: copia de PTN01 con las notas de Satie reordenadas en un ritmo nuevo.
- PTN03 intro: copia sin bombo, caja ni rim en los compases 1–2.
- SONG: 03 → 01 → 02 → 01, unos 47 s.

**FX (master):** VERB 15, VINYL 35, CRACKLE 25, TAPE 30, HISS 10, WOW 25, BITS 12, RATE /2, CUTOFF 87 (≈ 8 kHz), ISO HI −3 dB y GAIN +4 dB.

**MIX (ecualización por canal):**
- Corte de graves: caja 120 Hz, hats 300 Hz, rim 200 Hz y chops 80 Hz, para dejar sitio al bombo.
- Niveles: hats −4/−5 dB, rim −3 dB, frase −1 dB, notas −2 dB.
- Paneo: hats R15, rim L20 y notas alternadas L10/R10.

Los valores salen de guías de mezcla lofi ([LANDR](https://blog.landr.com/lo-fi-mixing), [Audient](https://audient.com/ko/tutorial/5-lo-fi-production-tips/), [Yamaha](https://hub.yamaha.com/proaudio/recording/how-to-create-lo-fi)), que no coinciden entre sí. Son un punto de partida para ajustar de oído.

**Medición del ensayo sin ventana:**
- Pico 0,80, sin NaN/Inf ni recortes.
- RMS durante la SONG en torno a −17 dB; la intro sin bombo baja a −25 dB.
- Antes del GAIN +4 dB; el nivel final no se midió.
- El kit guardado en vivo coincide archivo por archivo con el del ensayo.

### SATIE v2: las funciones de SMP-02 (2026-12-02)

El guion se amplió con las funciones de ADR-036 a ADR-039. El flip, los patrones, la cadena FX y la ecualización no cambian; todo lo nuevo se añade encima:

- **PCM24.** `prep_satie.sh` escribe los dos sampleos en 24 bit (mismos cortes y ganancias).
- **TAG.** Cada grupo de pads lleva color: acordes 1, frase y notas 2, KEYS 3, HITS 4.
- **KEYS PENTA.** La nota Si (B10) en C01–C16 con pentatónica menor. Con PITCH −3 queda en Sol# menor, es decir, Si mayor pentatónica, de −15 a +21 semitonos. Encaja sobre Emaj7–Bmaj7.
- **MODE HITS.** El sampleo de la melodía entero, cortado por ataques en D01 en adelante.
- **FLATTEN.** B04 (la frase con PITCH −3 y VINTAGE) pasa a `FLAT-001.wav`, con pitch 0 y perfil limpio; conserva TAG 2.
- **RECALL.** Con PTN02 en marcha y REC apagado, el guion toca una melodía de 12 corcheas en el banco C. Después, desde SEQ, RECALL (nueve X y A) la mete en PTN02 cuantizada, y suena en la SONG.
- **Ducking.** Los chops B02–B10 y las teclas C06–C12 van al bus A, con DUCK 50 %, SIDECHAIN A01 (bombo) y liberación de 250 ms.
- **En la SONG:**
  - DJFX HALF TIME en el último compás de PTN02;
  - ROLL 1/16 sobre el hat (A03), como redoble, en los dos últimos tiempos del compás 2 del último PTN01;
  - TAPE STOP en el último tiempo. Start para el transporte antes de que la cadena vuelva a PTN03 y un Start mantenido hace de pánico, todo con X aún pulsado (comando `down`/`up` del driver e2e).
- **SKIP-BACK.** Los últimos 30 s del master quedan en A06 (`SKIP-001.wav`).
- **SYSTEM.** Captura de AUDIO LOAD y MEMORY antes de guardar.

Duración estimada: ensayo 7,2 min, `console` 7,8 min y `live` 10,2 min.

**Ensayo sin ventana** (macOS, `--audio-frames 1024`, carpeta de datos nueva). Con el driver `disk` y bloques de 128 frames, el audio avanzó un 14,7 % más rápido que el reloj real: RECALL recuperó 11 notas, porque la primera quedó a más de una pasada de la última. Con 1024 frames ese driver va casi a tiempo real (−3,8 %). En la consola y en vivo el reloj es el del dispositivo de audio.
- **Estados:**
  - `PENTA KEYS ON C01-C16`;
  - `6 SLICES ASSIGNED TO D01-D06`: HITS encontró los seis ataques de la melodía. Sus inicios caen entre 15 y 26 ms después de los cortes manuales (D01 coincide con el inicio de la región);
  - `FLATTENED FLAT-001.WAV TO B04`;
  - `RECALLED 12 HITS TO PTN02`;
  - `RECORDED SKIP-001.WAV TO A06`;
  - `KIT SAVED`.
- **Kit guardado:**
  - `pocket-lofi-kit 9` con colores 1–4;
  - `mixer` con `DUCK A01 250 50 0 0`;
  - `fx` con `djfx 6`;
  - PTN02 con 12 golpes C06–C12;
  - samples PCM24 de origen, `FLAT-001.wav` y `SKIP-001.wav` (30 s).
- **Audio:**
  - sin NaN/Inf;
  - una muestra llega a 1,0 durante el último PTN01, antes del ROLL. Es el techo del limitador del master: la cadena manda GAIN +4 dB a él a propósito.
- **Informe:**
  - callback p99 4 %, máximo 5 %, 0 bloques fuera de plazo;
  - `tools/analyze_report.py`: PASA, con dos avisos:
    - RSS de 56,6 a 72,6 MiB entre cuartos, por el clip de skip-back de 30 s y el aplanado que entran al kit (11 MiB el primero);
    - un frame de 16,85 ms en MIX con vídeo dummy.

```sh
tools/demo/fetch_satie.sh userdata/satie/raw
tools/demo/prep_satie.sh userdata/satie/raw userdata/satie/samples
python3 -I tools/demo/session_satie.py live > /tmp/satie.txt
mkdir -p userdata/satie-live/samples && cp userdata/satie/samples/* userdata/satie-live/samples/  # carpeta nueva: ver nota
./build/desktop-release/pocket-lofi-e2e /tmp/satie.txt --data-root userdata/satie-live --theme dusty-jazz
```

**Usa una carpeta de datos nueva en cada ejecución.** FLATTEN y SKIP-BACK escriben `FLAT-NNN.wav` y `SKIP-NNN.wav` en `samples/`. Esos nombres se ordenan antes que `satie-*.wav` en SELECT WAV, así que en una segunda pasada el guion cargaría en B01 y B11 los WAV equivocados. El ensayo de la consola no tiene este problema, porque copia los samples a una carpeta nueva cada vez.

El modo `console` del mismo guion es el ensayo automático del port (CON-06, [README del port](../../packaging/portmaster/README.es.md)).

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

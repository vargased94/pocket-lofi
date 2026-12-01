# Manual de Pocket Lo-Fi 0.9

Sampler y secuenciador lo-fi para la RG35XX Pro (muOS) y escritorio. Todo funciona sin conexión y con los controles físicos. En escritorio, el teclado imita al mando: J/I/K/L son Y/X/B/A, 1–4 son L1/L2/R1/R2, las flechas son la cruceta, Shift es Select, Espacio es Start y Esc es Menu.

## Navegación

| Acción | Mando | Teclado |
|---|---|---|
| Perform, Chop, SEQ, FX | Select + Y / X / B / A | Shift + J / I / K / L |
| MIX, FILE, Projects, SETTINGS | Select + L1 / L2 / R1 / R2 | Shift + 1 / 2 / 3 / 4 |
| Página siguiente / anterior | — | Tab / Shift+Tab |
| Enlaces F1 / F2 de una página | Select + derecha / izquierda | F1 / F2 |
| Enlace F3 (POWER en SETTINGS) | Select + abajo | F3 |
| Volver; en Perform, salir | Menu (o B donde B no tiene otro uso) | Esc |
| Reproducir / parar; mantener 0,5 s: pánico | Start | Espacio |
| Armar REC | Select + Start | Shift + Espacio |

## Flujo básico

1. **Samples.** Copia WAV PCM16 (mono o estéreo, hasta 10 s y 1 MiB) en `userdata/samples`.
2. **Asignar.** En Perform, la cruceta elige un pad. Select+L2 abre el selector de WAV; A lo asigna.
3. **Tocar.** Y X B A disparan los cuatro pads del grupo; L1 L2 R1 R2 cambian de grupo.
4. **Recortar (Chop).** Marca inicio y fin con X (o L1/R1) y escucha con A. Y asigna la región a otro pad.
   - La cruceta arriba/abajo elige el parámetro y L2/R2 lo cambian: PITCH, REV, LOOP, GATE, CHOKE, PRF (perfil de sonido), SL (cortes) y ZOOM.
   - Select+arriba/abajo deshacen y rehacen.
5. **Secuenciar (SEQ).** A pone un paso, B lo quita, Y escucha la fila.
   - X recorre BPM, SWING, Q, BARS, NUDGE, PTN, COPY y CLEAR.
   - L1/R1 cambian de compás y L2/R2 la velocity.
   - Desde el campo PTN, Y abre SONG para encadenar patrones.
6. **Groove (SEQ, F2).** Plantillas de swing: STRAIGHT 50 %, LIGHT 54 %, MEDIUM 58 %, HEAVY 62 %, LAZY 66 % y MAXIMUM 75 %. A las aplica al patrón editado.
7. **Grabar en vivo.** Con REC armado y el transporte sonando, los pads que toques se graban en el patrón. La cuantización la fija Q.

## Sonido

**Perfiles por pad (Chop, PRF; descripción en F1 SOUND PROFILE):**
- **CLEAN:** el sonido original.
- **VINTAGE:** 12 bits y 26 kHz con agudos suaves.
- **DIGITAL:** 8 bits y 22 kHz, con aliasing.
- **ANALOG:** saturación suave y agudos cálidos.

**FX del master (página FX, 20 filas):** la cruceta arriba/abajo elige la fila e izquierda/derecha cambian ±1; L2/R2 cambian ±10; Y apaga la fila.

| Fila | Qué hace |
|---|---|
| DJFX | Efecto momentáneo: STUT 1/4–1/32 o REVERSE. Suena **mientras mantienes X**. |
| DELAY, TIME, SYNC, FDBK | Eco por envío. SYNC lo ajusta a divisiones de compás según el BPM. |
| VERB, SIZE | Reverb ligera por envío. |
| VINYL, CRACKLE, TAPE, HISS, WOW | Color de vinilo y cassette, ruido y oscilación. |
| BITS, RATE | Bitcrusher. |
| CUTOFF, RESO | Filtro pasa-bajos resonante. |
| ISO LO, ISO MID, ISO HI | Isolator de DJ; −24 = KILL. |
| GAIN | Ganancia antes del limitador, que nunca deja pasar de 0 dBFS. |

**PRESETS (FX, F1):** cinco de fábrica y cuatro de usuario. A carga el preset y X guarda los FX actuales en USER 1–4.

## Mezcla (MIX)

- **Canales.** Arriba/abajo eligen el pad e Y cambia el campo: VOL, PAN, CUT (corte de graves) o BUS.
- **Ajuste.** Izquierda/derecha ajustan fino y L2/R2 grueso (6 dB, 25 de pan, 3 pasos de corte).
- **Mute y solo.** A es mute y X es solo. Un pad en mute nunca suena; con algún solo activo, solo suenan los pads en solo.
- **Bancos y buses.** L1/R1 recorren los bancos A–D y una quinta vista, BUSES, con VOL, FILTER, DRIVE y mute para A, B y C. Los pads llegan a un bus con el campo BUS.
- **Medidores.** El de arriba muestra picos L/R y la sonoridad de corto plazo («S −14.2», en LUFS). LIM se enciende cuando actúa el limitador. Bajo la barra de volumen de cada pad hay una línea con su nivel.

## Grabar y exportar

- **Resample (FILE, F1 RECORD).** A empieza y termina; como mucho 5 s de la salida del master, con FX. El resultado se guarda en `samples/REC-NNN.wav` y queda en el pad seleccionado.
- **Exportar el beat (Projects, R1 o F3).** Pon un nombre con Y. Se renderiza SONG (o el patrón editado) una vez más la cola en `exports/NOMBRE.wav`, PCM16 a 48 kHz, y el mensaje indica sus LUFS.

## Proyectos

- **Kits.** Y pone el nombre, X guarda el kit y A abre el seleccionado. El kit guarda samples, regiones, perfiles, patrones, SONG, FX, mezcla y buses.
- **Paquetes.** L1 (F4) crea `exports/NOMBRE.plkit`. Los `.plkit` que copies en `userdata/imports` aparecen como PKG; A los importa como kit nuevo.
- **Recuperación.** Cada 30 s, si hubo cambios, la sesión se guarda en `recovery/` (tres copias). Aparecen como AUTOSAVE (AUTO) y se abren con A.

## Ajustes

- **SETTINGS:** THEME (ocho temas, cambio en vivo) y REC OFFSET (0–50 ms, compensación de latencia al grabar). Se guardan al instante.
- **SYSTEM, MIDI y POWER** (Select+derecha, Select+izquierda y Select+abajo): información del sistema, estado de MIDI (no incluido en la 1.0) y batería.
- **Si el audio cruje,** sube `AUDIO_FRAMES` en `Pocket Lo-Fi.sh` de 128 a 256 o 512.

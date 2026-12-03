# Manual de Pocket Lo-Fi 0.9

*[English](MANUAL.md) · Español*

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

1. **Samples.** Copia WAV PCM16 o PCM24 (mono o estéreo, también `WAVE_FORMAT_EXTENSIBLE`; hasta 30 s) en `userdata/samples`. Por encima de 96 kHz el máximo baja a unos 16 s; un PCM24 estéreo a 96 kHz llega a unos 21 s, porque el archivo no puede pasar de 12 MiB. Float, 8 y 32 bit no se admiten. Si un WAV no cabe, la app muestra WAV REJECTED y el pad no cambia.
2. **Asignar.** En Perform, la cruceta elige un pad. Select+L2 abre el selector de WAV; A lo asigna.
3. **Tocar.** Y X B A disparan los cuatro pads del grupo; L1 L2 R1 R2 cambian de grupo y Select+izquierda/derecha cambian de banco (A–D).
   - **ROLL (note repeat).** Select+abajo recorre ROLL OFF → 1/8 → 1/16 → 1/32. Mientras está activo, cada pad que mantengas se repite en esa división del tempo y la cabecera de Perform muestra, por ejemplo, `ROLL 1/16`. Con el transporte en marcha, las repeticiones caen en la rejilla del patrón (con su swing); parado, siguen el tempo del patrón desde la pulsación. Al soltar el pad se detiene; ROLL OFF corta todas las repeticiones.
   - **Skip-back.** Select+arriba guarda los últimos 30 s de la salida del master en el pad seleccionado (ver «Grabar y exportar»).
   - **Color.** Un pad con TAG (Chop) muestra una franja de color con la paleta del tema.
   - **Cambio de controles.** Con el mando, Select+arriba/abajo ya no cambian de banco: el banco queda en Select+izquierda/derecha. En el teclado siguen sirviendo arriba/abajo sin Shift.
4. **Recortar (Chop).** Marca inicio y fin con X (o L1/R1) y escucha con A. Y asigna la región a otro pad.
   - La cruceta arriba/abajo elige el parámetro y L2/R2 lo cambian: PITCH, REV, LOOP, GATE, CHOKE, PRF (perfil de sonido), SL (cortes), ZOOM, MODE, KEYS y TAG.
   - **MODE** decide cómo se corta la región:
     - **EQUAL:** SL cortes iguales, como antes.
     - **1/4, 1/8, 1/16:** un corte por nota al BPM del patrón editado en SEQ, desde el inicio de la región y hasta 16. Lo que sobra al final se descarta.
     - **HITS:** el inicio de la región más los ataques detectados en ella, hasta 16 cortes. Es una detección aproximada: con ataques suaves puede dar pocos cortes.
   - **KEYS** (OFF, CHROM, MAJOR, MINOR, DORIAN, PENTA): al asignar con Y, la región entera va a 16 pads seguidos, cada uno con su nota de la escala sobre el PITCH del pad. Si la nota más alta pasa de +24 semitonos, todo baja de octava en octava. Si los 16 pads no caben desde el destino (pasarían de D16), elige A01, B01, C01 o D01.
   - **TAG** (OFF, 1–6): color del pad, visible en Perform.
   - Select+arriba/abajo deshacen y rehacen, también MODE, KEYS y TAG.
5. **Secuenciar (SEQ).** A pone un paso, B lo quita, Y escucha la fila.
   - X recorre BPM, SWING, Q, BARS, NUDGE, PTN, COPY, CLEAR y RECALL.
   - **RECALL:** A inserta los golpes que tocaste en la última pasada del patrón editado mientras sonaba el transporte (no en SONG), aunque REC estuviera apagado. Se cuantizan con Q y no se duplican los que ya estaban. El mensaje indica «RECALLED N HITS TO PTNxx»; si no hay nada, «NOTHING TO RECALL / PLAY PADS WITH PLAY ON».
   - L1/R1 cambian de compás y L2/R2 la velocity.
   - Desde el campo PTN, Y abre SONG para encadenar patrones.
6. **Groove (SEQ, F2).** Plantillas de swing: STRAIGHT 50 %, LIGHT 54 %, MEDIUM 58 %, HEAVY 62 %, LAZY 66 % y MAXIMUM 75 %. A las aplica al patrón editado.
7. **Grabar en vivo.** Con REC armado y el transporte sonando, los pads que toques se graban en el patrón, también las repeticiones de ROLL. La cuantización la fija Q. Con ROLL 1/32, al cuantizar a 1/16 se pueden perder la mitad de las repeticiones (un pad no se repite en el mismo tick).

## Sonido

**Perfiles por pad (Chop, PRF; descripción en F1 SOUND PROFILE):**
- **CLEAN:** el sonido original.
- **VINTAGE:** 12 bits y 26 kHz con agudos suaves.
- **DIGITAL:** 8 bits y 22 kHz, con aliasing.
- **ANALOG:** saturación suave y agudos cálidos.

**FX del master (página FX, 20 filas):** la cruceta arriba/abajo elige la fila e izquierda/derecha cambian ±1; L2/R2 cambian ±10; Y apaga la fila.

| Fila | Qué hace |
|---|---|
| DJFX | Efecto momentáneo: STUT 1/4–1/32, REVERSE, TAPE STOP, HALF TIME o RPT 1/4, 1/8, 1/16. Suena **mientras mantienes X**. |
| DELAY, TIME, SYNC, FDBK | Eco por envío. SYNC lo ajusta a divisiones de compás según el BPM. |
| VERB, SIZE | Reverb ligera por envío. |
| VINYL, CRACKLE, TAPE, HISS, WOW | Color de vinilo y cassette, ruido y oscilación. |
| BITS, RATE | Bitcrusher. |
| CUTOFF, RESO | Filtro pasa-bajos resonante. |
| ISO LO, ISO MID, ISO HI | Isolator de DJ; −24 = KILL. |
| GAIN | Ganancia antes del limitador, que nunca deja pasar de 0 dBFS. |

**Modos de interpretación del DJFX:**
- **TAPE STOP:** el audio frena hasta pararse en un pulso y después queda en silencio.
- **HALF TIME:** cada pulso suena a media velocidad, una octava abajo.
- **RPT 1/4, 1/8, 1/16:** beat repeat cuantizado. Repite el último trozo de esa división, alineado con la rejilla del transporte; parado, empieza en el momento de la pulsación.

**PRESETS (FX, F1):** cinco de fábrica y cuatro de usuario. A carga el preset y X guarda los FX actuales en USER 1–4.

## Mezcla (MIX)

- **Canales.** Arriba/abajo eligen el pad e Y cambia el campo: VOL, PAN, CUT (corte de graves) o BUS.
- **Ajuste.** Izquierda/derecha ajustan fino y L2/R2 grueso (6 dB, 25 de pan, 3 pasos de corte).
- **Mute y solo.** A es mute y X es solo. Un pad en mute nunca suena; con algún solo activo, solo suenan los pads en solo.
- **Bancos y buses.** L1/R1 recorren los bancos A–D y una quinta vista, BUSES, con VOL, FILTER, DRIVE, DUCK y mute para A, B y C. Los pads llegan a un bus con el campo BUS.
- **Sidechain (ducking).** DUCK (0–100 %, en pasos de 10) es cuánto baja cada bus cuando suena el pad clave. La fila SIDECHAIN, debajo de los buses, elige:
  - **KEY:** el pad que dispara el ducking (OFF o A01–D16). Izquierda/derecha mueven un pad y L2/R2 un banco.
  - **REL:** con Y pasas a la liberación (60, 100, 150, 200, 250, 300, 400 o 500 ms).
  - Cada golpe del pad clave baja los buses en unos 2 ms y luego vuelven a su nivel en el tiempo de REL. Depende de los golpes del pad clave, no de su volumen, y solo afecta a los pads que van a un bus.
- **Medidores.** El de arriba muestra picos L/R y la sonoridad de corto plazo («S −14.2», en LUFS). LIM se enciende cuando actúa el limitador. Bajo la barra de volumen de cada pad hay una línea con su nivel.

## Grabar y exportar

En la página RECORD (FILE, F1) hay tres acciones. Todas trabajan sobre el pad seleccionado en Perform, guardan un WAV PCM16 nuevo en `samples/` sin sobrescribir ninguno y no borran el WAV anterior del pad.

| Acción | Mando | Teclado | Resultado |
|---|---|---|---|
| Resample | A | L | A empieza y termina; como mucho 5 s de la salida del master, con FX. Se guarda en `samples/REC-NNN.wav`. |
| Skip-back | X (o Select+arriba en Perform) | I (o Shift+arriba en Perform) | Los últimos 30 s del master, sin armar nada y sin el silencio inicial. Se guarda en `samples/SKIP-NNN.wav`. Si no sonó nada: «NOTHING PLAYED IN THE LAST 30 S». |
| Aplanar pad (FLATTEN) | Y | J | Renderiza el pad tal como suena (región, pitch, reverse y perfil) en `samples/FLAT-NNN.wav` y lo pone en su lugar. Conserva loop, gate, choke y color. Un pad en loop da una pasada; el tope es 30 s, con el aviso «CUT AT 30 S». No incluye el mixer ni el master. |

- **Recuperar lo tocado (SEQ, RECALL).** Si tocaste pads con el transporte en marcha y sin REC, RECALL los pasa al patrón editado (ver «Flujo básico», paso 5).
- **Exportar el beat (Projects, R1 o F3).** Pon un nombre con Y. Se renderiza SONG (o el patrón editado) una vez más la cola en `exports/NOMBRE.wav`, PCM16 a 48 kHz, y el mensaje indica sus LUFS.

## Proyectos

- **Kits.** Y pone el nombre, X guarda el kit y A abre el seleccionado. El kit guarda samples, regiones, perfiles, colores de pad, patrones, SONG, FX, mezcla, buses y sidechain.
- **Paquetes.** L1 (F4) crea `exports/NOMBRE.plkit`. Los `.plkit` que copies en `userdata/imports` aparecen como PKG; A los importa como kit nuevo.
- **Recuperación.** Cada 30 s, si hubo cambios, la sesión se guarda en `recovery/` (tres copias). Aparecen como AUTOSAVE (AUTO) y se abren con A.

## Ajustes

- **SETTINGS:** THEME (ocho temas, cambio en vivo) y REC OFFSET (0–50 ms, compensación de latencia al grabar). Se guardan al instante.
- **SYSTEM, MIDI y POWER** (Select+derecha, Select+izquierda y Select+abajo): información del sistema, estado de MIDI (no incluido en la 1.0) y batería.
- **Monitor de SYSTEM.** Se actualiza una vez por segundo mientras la página está abierta:
  - **AUDIO LOAD:** carga media y pico del callback de audio en el último segundo, y LATE, los bloques de ese segundo que pasaron de su plazo.
  - **MEMORY:** memoria residente (RSS), MB del kit y MB del anillo de skip-back. En macOS, RSS es el pico y no el valor actual.
- **Si el audio cruje,** sube `AUDIO_FRAMES` en `Pocket Lo-Fi.sh` de 256 a 512. El lanzador además pone el gobernador de CPU `performance` mientras la app corre (`CPU_GOVERNOR`).

# Hybrid Sampling
64 pads A01–D16; pool de assets inmutables, regiones [startFrame,endFrame) en frames de fuente. WAV PCM16/24 y float32 mono/estéreo; validar cabecera, límites, tamaño y canales. Decodificar fuera de audio. Pitch ratio 2^(semitonos/12) × sourceRate/outputRate. Varispeed altera duración; stretch independiente posterior. One-shot, gate, loop, reverse, trim, gain, pan, envelope, choke. Identificador por trigger para release aunque cambie banco. 32 voces objetivo; libre > release > menor nivel > antigua, fundido acotado preasignado. No leer fuera de región al interpolar; tratar loops y reverse explícitamente.

Chopping manual y equidistante inicial, transientes posterior. Asignar regiones sin copiar WAV; preescucha, zoom, ajuste fino, undo. No modificar original. Perfiles seleccionables: limpio, vintage/digital/analógico como familias propuestas; parámetros versionados de interpolación, cuantización, reducción de tasa y coloración; nombres/valores exactos pendientes. Separar carácter por voz de FX por bus. No afirmar emulación exacta.

Pruebas: impulso, seno pitch, región de un frame, reverse, loop, gate/release tras cambio de banco, choke, stealing sin clic excesivo, WAV inválido, pool compartido y retiro seguro.

## Perform de escritorio

A01–D16 tienen cursores one-shot independientes. Cambiar de banco solo cambia la selección de UI. Un worker prepara el WAV y la forma de onda; main publica una instantánea inmutable por bloque. Dos slots acotados permiten retirar el anterior tras confirmación del callback, con un único cambio pendiente. El callback usa punteros prestados y reinicia las voces de pads sustituidos. Los demás cursores se conservan y la destrucción de recursos ocurre fuera de audio. Los disparos distintos se conservan en una máscara de 64 bits; los duplicados del mismo pad dentro de un bloque se coalescen. El kit preparado se limita a 120 MiB de WAV y PCM, con dos kits durante una sustitución completa. Cada WAV puede durar hasta 30 s, con un archivo de hasta 12 MiB y un clip convertido de hasta 12 MiB (ADR-035). La conversión usa un buffer temporal de hasta 48 MiB en el worker y el kit guarda solo el clip. Validar este presupuesto y la carga con 64 voces en la consola.

### Chop de escritorio

Chop edita el pad seleccionado sobre su forma de onda completa. Inicio y fin son frames de fuente, validados con `start < end ≤ frames`, y una región puede durar un solo frame. Al asignar, el pad destino comparte el asset inmutable del origen y guarda solo la región. No se copia ni se modifica el WAV, y la memoria del kit cuenta cada asset una vez. Main convierte la región a frames de salida, redondea el inicio hacia abajo y el fin hacia arriba, y publica la vista con el mecanismo de dos slots. El callback reproduce `[start, end)` con cursores acotados al clip. La forma de onda de la región se calcula en main al asignar.

La preescucha usa una voz independiente de los pads. Main empaqueta pad, inicio y fin en una palabra atómica de 64 bits. El callback toma la última petición por bloque y la valida contra el clip publicado. Un cambio de kit descarta la petición pendiente y detiene la preescucha, y main rechaza preescuchas mientras haya un kit pendiente. ### Pitch de escritorio

Cada pad tiene un pitch de −24 a +24 semitonos, como varispeed. Como los clips se convierten a la tasa de salida antes de reproducirse, el paso por frame es `2^(st/12)`. Se calcula con una tabla constante de 12 valores en punto fijo 32.32, desplazada por octavas, sin depender de `libm`. La posición de la voz avanza en ese punto fijo, así que la duración y el resultado son deterministas: +12 lee una de cada dos muestras y −12 dura el doble. Las muestras enteras se copian sin interpolar, de modo que pitch 0 es idéntico al comportamiento anterior. Las fracciones usan Hermite de cuatro puntos (Catmull-Rom), el valor previsto para el perfil Balanced. Los vecinos se acotan a la región, así que nunca se lee fuera de ella. El primer y el último intervalo repiten la muestra del borde. La preescucha de Chop lleva el pitch en la palabra atómica de la petición. Las pruebas incluyen el seno con pitch: duraciones exactas, error interior <5·10⁻⁵, centinelas fuera de región y cero operaciones de heap.

### Reverse y loop de escritorio

La voz avanza por la región en orden de reproducción, `k = 0..len−1`. Reverse lee `end − 1 − k`. En loop, la posición vuelve al inicio con su fracción y los vecinos de Hermite dan la vuelta a la región, de modo que la costura es continua. Sin loop, los vecinos se acotan a la región. En ningún caso se lee fuera de ella. Un pad en loop arranca con la primera pulsación y se detiene con la siguiente. También se detiene al sustituir el pad, el kit o su modo. La petición de preescucha empaqueta reverse y loop junto con la longitud menos uno. Las pruebas cubren:

- orden exacto en reverse y en loop;
- loops más cortos que el paso y de un frame;
- costura continua con un periodo exacto de seno, con error menor de 5·10⁻⁵ hacia delante y en reverse;
- centinelas fuera de región;
- conmutación del loop;
- retiro de la voz al cambiar el modo;
- cero operaciones de heap.

### Cortes, zoom y undo de Chop

Los cortes equidistantes dividen la región en N partes, de 1 a 16 y nunca más que frames. El corte `i` es `[start + len·i/N, start + len·(i+1)/N)`, así que los cortes cubren la región exactamente y sin solaparse. La asignación crea un pad con región por corte en pads consecutivos, en un único cambio de kit. Rechaza el conjunto si no cabe hasta D16. Se guardan como regiones normales, sin cambio de formato.

El zoom (1×–16×) resume en main solo los frames visibles. Los marcadores fuera de la vista no se dibujan.

El undo/redo guarda hasta 32 instantáneas de región, pitch, modos, choke y cortes. Una edición nueva vacía el redo. Navegar no se registra: cursor, paso, zoom y parámetro seleccionado.

### Gate, choke y pánico de escritorio

Main publica los triggers y releases en una cola SPSC acotada de 256 `AudioCommand` (`src/core/audio_command.hpp`). Cada comando lleva el pad y el identificador del trigger. El callback consume la cola completa en orden FIFO al empezar cada bloque, en un bucle acotado por la capacidad. Después aplica los releases de respaldo y el pánico.

- **Releases que nunca se pierden:** los triggers no pueden ocupar las últimas 64 entradas, y un trigger rechazado se cuenta y se avisa. Si un release no cabe, se guarda en un respaldo atómico por pad con su identificador.
- **Gate:** el release solo apaga la voz de su propio trigger, aunque haya cambiado el banco. Gate + loop suena mientras se mantiene el pad.
- **Choke:** un trigger apaga las demás voces de su grupo (1–16) antes de arrancar.
- **Fundido:** gate, choke y pánico usan un fundido lineal de 96 frames con ganancia `fade/96`.
- **Pánico:** un indicador atómico que nunca se pierde.

Pruebas:

- semántica de la cola y su reserva, y estrés con dos hilos y 200 000 comandos;
- el gesto de mantener pulsado, incluido el desbordamiento del reloj;
- el release ligado a su identificador;
- choke por grupo, pánico de voces y preescucha, y fundidos exactos;
- límites reales de la cola de `AudioOutput` con el dispositivo en pausa;
- identidad del pad tras cambiar de banco;
- cero operaciones de heap.

Las regiones se guardan y reabren con el kit v2 de [ADR-019](../decisions/ADR-019.md), el pitch con el v3 de [ADR-020](../decisions/ADR-020.md), reverse y loop con el v4 de [ADR-021](../decisions/ADR-021.md), y gate y choke con el v5 de [ADR-022](../decisions/ADR-022.md). Al reabrir, cada WAV se decodifica una vez y los pads que lo comparten vuelven a usar el mismo asset.

### Perfiles de sonido (PR-01, ADR-032)

`src/core/sound_profile.hpp` define CLEAN, VINTAGE, DIGITAL y ANALOG (parámetros versión 1).
- **Orden en la voz.** Tras la interpolación (DIGITAL usa vecino más cercano) y antes del corte de graves y la mezcla. VINTAGE filtra antes y después de la retención para no plegar agudos; DIGITAL pliega a propósito.
- **Estado.** Cada voz y el preview tienen su propio estado; los coeficientes se calculan por frecuencia en `setMixer`. CLEAN es bit-exacto.
- **Edición.** PRF en Chop recorre los perfiles con undo; la página SOUND PROFILE (F1 en Chop) los describe y marca el del pad.
- **Kit.** Se guarda en el kit v8.

### PCM24 (SMP-02, ADR-036)

`WavClip::loadPcm16` acepta WAV RIFF PCM de **16 o 24 bit**, mono o estéreo, con la etiqueta 1 o `WAVE_FORMAT_EXTENSIBLE` ([ADR-036](../decisions/ADR-036.md)).
- **Extensible.** Exige el subformato PCM y que los bits válidos coincidan con los del contenedor.
- **Rechazados.** Float, 8 y 32 bit, extensible float o con menos bits válidos, y datos truncados. El pad queda intacto.
- **Conversión.** SDL 2.32.10 amplía el PCM24 a `AUDIO_S32LSB`; después se convierte a float32 estéreo a la tasa de salida, igual que el PCM16.
- **Límites.** Los de ADR-035: 30 s, archivo de 12 MiB y clip de 12 MiB. El límite del archivo cuenta las muestras tal como están guardadas (3 bytes en PCM24), así que el PCM24 estéreo llega a 30 s hasta 48 kHz y a unos 21 s a 96 kHz.
- **Kit.** El asset se guarda con los bytes originales, sin pasar a PCM16, y vuelve a abrirse igual. El formato del kit no cambia.

### Skip-back del master (SMP-02, ADR-036)

`AudioOutput::open` reserva un anillo de **30 s** de float32 estéreo a la tasa negociada (10,99 MiB a 48 kHz) y `close` lo libera. Si la reserva falla, el skip-back queda desactivado y la reproducción sigue.
- **Callback.** Copia cada bloque del master, después del medidor, al anillo. Es una copia acotada de 2 × N floats, sin heap, locks ni I/O.
- **Congelación por testigo.** `requestSkipBack` (main) publica un testigo; el callback deja de escribir y lo confirma. `takeSkipBack` copia el anillo del frame más antiguo al más nuevo, quita el silencio inicial por debajo de 1/65536 y levanta la congelación. Una segunda petición mientras hay otra pendiente se rechaza.
- **Toma.** El worker la guarda como `samples/SKIP-NNN.wav` (PCM16, sin sobrescribir) y la asigna al pad seleccionado al pedirla, como el resample. Sin audio en los últimos 30 s, avisa «NOTHING PLAYED IN THE LAST 30 S».
- **Memoria.** Unos 11 MiB más de RSS mientras el dispositivo está abierto. SYSTEM los muestra como `SKIP` en la fila MEMORY (ADR-039). Falta medirlos en la consola junto con dos kits durante una sustitución.

### Chop: MODE, KEYS y TAG (SMP-02, ADR-038)

Tres parámetros nuevos van después de ZOOM: **MODE**, **KEYS** y **TAG**. Los tres forman parte del undo de Chop. Los ataques detectados son datos derivados y no se deshacen.
- **MODE** decide cómo se corta la región:
  - **EQUAL:** N cortes iguales (SLICES), como antes.
  - **1/4, 1/8 y 1/16:** un corte por nota al BPM del patrón editado en SEQ (acotado a 30–300), desde el inicio de la región y hasta 16. Lo que sobra al final se descarta; una región más corta que una nota es un solo corte.
  - **HITS:** el inicio de la región más los ataques detectados dentro de ella, hasta 15 (16 cortes en total).
- **KEYS** (OFF, CHROM, MAJOR, MINOR, DORIAN, PENTA): al asignar (Y), la **región entera** va a 16 pads consecutivos, cada uno con el pitch del pad más el intervalo de la escala (PENTA es la pentatónica menor). Si la nota más alta supera +24 semitonos, todo el juego baja de octava en octava; si aun así queda fuera de ±24, la asignación se rechaza. Usa el pitch por pad de ADR-020, sin DSP nuevo.
- **TAG**: el color del pad, OFF o 1–6 ([ADR-039](../decisions/ADR-039.md)). Se asigna con los pads y se guarda en el kit v9.
- **Asignación.** Los cortes o las 16 teclas ocupan el pad destino y los siguientes, y deben caber hasta D16.

**Detector de ataques** (`src/core/onset_detect.hpp`, diseño propio):
- compara la energía de ventanas de 5 ms con la media de las cuatro anteriores;
- un ataque es una subida de al menos +6 dB, por encima de −50 dBFS, que además es un máximo local;
- la posición se refina al primer frame que alcanza ¼ del pico de esa ventana;
- de dos ataques a menos de 60 ms queda el más fuerte, y del total los 15 más fuertes, en orden temporal;
- corre en main al cambiar la región o el modo (`needsOnsets`), con memoria fija y sin tocar audio.

HITS es heurístico: con ataques suaves puede dar pocos cortes, y EQUAL y los modos de rejilla siguen disponibles.

### Aplanar pad (FLATTEN, SMP-02, ADR-038)

En la página RECORD, Y (teclado J) renderiza el pad seleccionado fuera de línea en el worker con `renderPadOffline` ([ADR-038](../decisions/ADR-038.md)).
- **Qué incluye.** Región, pitch, reverse, perfil y envolvente de la voz. No incluye el canal del mixer ni el master.
- **Duración.** Un pad en loop renderiza una pasada; un one-shot, hasta que termina la voz, sin el silencio final. El tope es de 30 s, con un fundido de 10 ms y el aviso «CUT AT 30 S».
- **Resultado.** Escribe `samples/FLAT-NNN.wav` (PCM16, sin sobrescribir), que reemplaza al pad. Conserva loop, gate, choke y color; pitch, reverse, región y perfil quedan aplicados en el audio. El WAV anterior no se borra.
- **Rechazos.** Un pad vacío o silencioso no se aplana. El presupuesto de 120 MiB del kit se aplica igual que en una importación.

### Ducking en `PadVoices` (SMP-02, ADR-039)

La envolvente del sidechain vive en `PadVoices` y se aplica a la ganancia de cada bus A/B/C ([ADR-039](../decisions/ADR-039.md); parámetros y formato en MIXER.md).
- **Disparo.** Cada golpe que suena en el pad clave inicia un ataque lineal de 2 ms (`rate/500` frames) desde el nivel actual hacia 1.
- **Liberación.** Después decae linealmente a 0 en el tiempo de liberación elegido.
- **Aplicación.** Cada bus multiplica su ganancia por `1 − profundidad × envolvente`, frame a frame.
- **Sin buses.** La envolvente solo avanza mientras hay pads en buses. Si no los hay, el pad clave no la inicia, para que no quede un ataque pendiente.
- **Callback.** Estado fijo, sin heap ni locks.

# Hybrid Sampling
64 pads A01–D16; pool de assets inmutables, regiones [startFrame,endFrame) en frames de fuente. WAV PCM16/24 y float32 mono/estéreo; validar cabecera, límites, tamaño y canales. Decodificar fuera de audio. Pitch ratio 2^(semitonos/12) × sourceRate/outputRate. Varispeed altera duración; stretch independiente posterior. One-shot, gate, loop, reverse, trim, gain, pan, envelope, choke. Identificador por trigger para release aunque cambie banco. 32 voces objetivo; libre > release > menor nivel > antigua, fundido acotado preasignado. No leer fuera de región al interpolar; tratar loops y reverse explícitamente.

Chopping manual y equidistante inicial, transientes posterior. Asignar regiones sin copiar WAV; preescucha, zoom, ajuste fino, undo. No modificar original. Perfiles seleccionables: limpio, vintage/digital/analógico como familias propuestas; parámetros versionados de interpolación, cuantización, reducción de tasa y coloración; nombres/valores exactos pendientes. Separar carácter por voz de FX por bus. No afirmar emulación exacta.

Pruebas: impulso, seno pitch, región de un frame, reverse, loop, gate/release tras cambio de banco, choke, stealing sin clic excesivo, WAV inválido, pool compartido y retiro seguro.

## Perform de escritorio

A01–D16 tienen cursores one-shot independientes. Cambiar de banco solo cambia la selección de UI. Un worker prepara el WAV y la forma de onda; main publica una instantánea inmutable por bloque. Dos slots acotados permiten retirar el anterior tras confirmación del callback, con un único cambio pendiente. El callback usa punteros prestados y reinicia las voces de pads sustituidos. Los demás cursores se conservan y la destrucción de recursos ocurre fuera de audio. Los disparos distintos se conservan en una máscara de 64 bits; los duplicados del mismo pad dentro de un bloque se coalescen. El kit preparado se limita a 120 MiB de WAV y PCM, con dos kits durante una sustitución completa. Validar este presupuesto y la carga con 64 voces en la consola.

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

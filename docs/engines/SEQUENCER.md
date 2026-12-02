# Hybrid Groove
960 PPQ, 4/4 inicial, patrones 1–4 compases, 16–64 semicorcheas, 16 patrones iniciales propuestos. Step editing y grabación real overdub; velocity digital fija editable, MIDI posterior. Evento: id, padId, tick base, microOffset, velocity, duración opcional, orden estable. Guardar posición musical, no frames absolutos. Reloj audio 64 bits y fase fraccionaria sin deriva. Frames/tick = Fs*60/(BPM*PPQ). Swing s=0.5 recto; retraso de semicorchea impar = (2s-1)*duración de paso. A 85 BPM, 57% =24.706 ms. Cuantización parcial t'=t+q*(grid-t); definir grid recto o groove explícitamente, no aplicar swing dos veces. Microtiming firmado; eventos negativos cruzan frontera con lookahead y política explícita al arrancar. Cambio de patrón al compás siguiente, colas de FX continúan. Cadenas y automatización posterior.

## Secuenciador de escritorio (DESK-27)

Primer incremento: un compás de 16 semicorcheas a 960 PPQ sobre los 16 pads del banco activo, con BPM 30–300 (85 por defecto) y swing 50–75 %. Velocity fija en 100 y sin efecto en la ganancia todavía.

- **Patrón:** `Pattern` (`src/core/sequencer.hpp`) tiene capacidad fija de 1 024 eventos ordenados por tick y pad. Main conserva la copia de edición y publica instantáneas en dos ranuras, como con los kits.
- **Reloj:** `SequencerClock` corre dentro del callback. El tiempo musical va en centésimas de tick, así que el swing `(2s−1) × paso` es exacto. Cada frame se calcula desde un ancla con aritmética entera, `time·rate·60 / (bpm·960·100)` redondeado hacia abajo, en lugar de acumularse. Un cambio de tempo mueve el ancla a la posición actual. Un cambio de patrón reubica el siguiente evento: un paso posterior suena en este compás, uno ya pasado espera al siguiente y uno borrado no suena.
- **Disparo exacto:** `renderSequenced` renderiza las voces hasta el frame de cada golpe y dispara en ese frame. Los loops del secuenciador se reinician en cada paso en lugar de alternarse.
- **Transporte:** Start corto alterna play/stop; mantenido es el pánico. Play empieza en el inicio del compás.
- **Guardado:** el patrón viaja con el kit en el archivo `pattern` de [ADR-023](../decisions/ADR-023.md).

Probado:

- una hora a 85 BPM con swing del 57 %: los 30 600 golpes caen en el frame calculado de forma independiente, con cero de desviación;
- eventos en límites de bloque con bloques de 1, 120, 128, 6 000 y 7 000 frames;
- swing del 50, 57 y 60 % contra los valores de SEQUENCER;
- cambios de tempo y de patrón, play/stop y simultaneidad;
- disparo exacto dentro del bloque y cero operaciones de heap.

Pendientes: grabación en vivo/overdub, microtiming, cuantización, varios compases y patrones, cadenas, aplicar la velocity, política de eventos tardíos y compensación de entrada. La grabación y la cuantización se resolvieron en DESK-28.

## Grabación en vivo (DESK-28)

Select+Start (Shift+Espacio) arma REC. Con REC armado y el transporte en marcha, cada pad que el callback aplica vuelve a main con su pad y su posición recta dentro del patrón. La posición es la del frame en que suena el golpe, el inicio del bloque, sin compensar todavía la latencia de entrada. Vuelve por una cola SPSC de retorno de 256 entradas (audio produce, main consume). Si se llena, el golpe se descarta y se cuenta.

- **Cuantización:** main aplica `t' = t + q·(grid − t)` hacia la semicorchea recta más cercana (`quantizeTick`), redondea al tick y da la vuelta al compás. Q va de 0 a 100 % en pasos de 5 y es un ajuste de sesión en SEQ (X EDIT). El swing solo se aplica al reproducir golpes en grid, así que nunca se aplica dos veces.
- **Overdub:** se añaden eventos; un duplicado exacto se ignora. Un golpe tocado antes del paso y cuantizado hacia delante no se duplica en la misma pasada: el secuenciador omite ese pad durante medio paso después del golpe en vivo.
- **Cuadrícula:** muestra y borra (B) cualquier golpe dentro de cada semicorchea, también los que quedan fuera de grid.
- **Orden en el callback:** primero lee la orden de transporte y después el patrón. Main publica la última edición antes de dar play, así que el transporte nunca arranca con un tempo anterior.

Probado:

- cuantización a 0, 50, 100 y 35 %, redondeo, vuelta del compás y límites;
- golpes fuera de grid;
- posición del reloj;
- omisión del golpe duplicado;
- grabación real con `AudioOutput`: no graba parado ni desarmado, conserva el orden y no descarta nada;
- flujo SDL con audio capturado: cada golpe vivo se guardó en la cuantización exacta de su frame, sin duplicados en la pasada de grabación, y el compás siguiente y la reapertura sonaron en frames exactos.

## Compases y velocity (DESK-29)

- **Compases:** los patrones tienen de 1 a 4 compases (64 semicorcheas), dentro del formato de ADR-023, con un límite de 1 024 eventos. BARS se edita en X EDIT, después de Q. Reducir compases se rechaza mientras queden golpes en los que se eliminarían. L1/R1 cambian el compás visible; el cabezal solo se dibuja en el compás que suena.
- **Velocity:** cada golpe escala la voz de forma lineal, `velocity/100`. 100 conserva exactamente el nivel anterior y 127 son +2,1 dB, con la salida acotada a ±1. L2/R2 cambian en ±5 la velocity de los golpes de la celda (1–127). La celda se llena según la velocity (100 o más la llena) y la cabecera muestra el valor. Los golpes de Perform y los grabados usan 100.
- **Corrección:** el lector del patrón limitaba los ticks a 4 dígitos, suficiente para un compás pero no para cuatro (tick máximo 15 359). Lo detectó la prueba nueva.

Probado:

- dos compases con tiempos exactos, vuelta al compás 1, paso mostrado y cuantización sobre la longitud total;
- `setBars` con rechazo, `adjustVelocity` con límites y cuatro compases guardados y reabiertos;
- ganancia por velocity exacta;
- velocity llevada hasta el disparo del secuenciador, confirmada con una mutación;
- flujo SDL con un patrón de 2 compases y velocity 50, 100 y 125: los 30 golpes de las cuatro capturas fueron exactos en frame y amplitud, antes y después de reabrir.

## Microtiming y 16 patrones (DESK-30, DESK-31)

Según [ADR-024](../decisions/ADR-024.md).

- **Microtiming:** cada golpe lleva un desplazamiento de −119 a +119 ticks, sumado después del swing de su paso. El tiempo de reproducción se reduce módulo la longitud del patrón: un golpe del paso 1 adelantado suena justo antes del compás 1 siguiente, también en la primera vuelta. El reloj ordena los golpes por ese tiempo (`playTime`) al recibir cada patrón, con una ordenación acotada y sin heap.
- **Grabación:** `quantizeHit` sustituye a `quantizeTick`. Busca la semicorchea *con swing* más cercana, guarda ese paso como base y conserva `(1 − Q)` de la distancia como desplazamiento, redondeado al tick. Así el swing nunca se aplica dos veces.
- **NUDGE:** en X EDIT, después de BARS, izquierda/derecha mueven ±5 ticks y arriba/abajo ±1 los golpes de la celda. La cabecera muestra MT.
- **16 patrones:** PTN01–PTN16, cada uno con su BPM, swing y compases. El campo PTN de X EDIT elige el patrón editado. Parado, ese es el que suena al dar play. Sonando, el cambio se publica marcado «en el compás siguiente»: el callback lo retiene y `renderSequenced` termina el patrón actual hasta su línea de compás, cambia (`switchTo`) y sigue con el nuevo desde su inicio, con su propio tempo, en el mismo bloque. La cabecera muestra `PTN01>02` mientras espera y el tempo del patrón que suena.
- **Corrección:** cuando la línea de compás caía justo al final de un bloque de 128 frames, el cambio se saltaba ese compás y todos los alineados siguientes. Ocurría según dónde quedara el ancla tras un cambio de tempo (8 de 30 corridas en Release). Ahora un compás en el final exacto del bloque cambia al terminarlo.

Probado:

- microtiming con swing, vuelta del golpe adelantado, orden por tiempo real y límites ±119;
- `quantizeHit` a Q 0/50/100 con swing, empates y vuelta del patrón;
- cambio en el compás con frame exacto dentro del bloque (110 BPM, frame 104 727) y con el compás alineado al bloque (300 BPM, frame 38 400), cuya regresión confirma una mutación; también con el `AudioOutput` real;
- traza aislada de cambio de tempo seguido de cambio en compás: 0 de 45 atascos (antes 5–6 de 15);
- flujo SDL con audio capturado, en Release y ASan: PTN01 a 120 BPM con swing 60 % y NUDGE −5/+13, PTN02 a 100 BPM, cambio pedido a mitad de compás y grabación a Q 50 %. Todas las capturas coinciden muestra a muestra con un modelo independiente, antes y después de reabrir, y los golpes grabados guardan el tick y el desplazamiento que predice el modelo.

DESK-32 añade COPY y CLEAR según [ADR-025](../decisions/ADR-025.md). Ambas operaciones se aplican en main. El destino activo o en cola se protege durante el transporte. CLEAR guarda los parámetros de la ranura en memoria durante la sesión. El kit sigue omitiendo ranuras vacías.

## Cadena temporal (DESK-33)

SONG edita hasta 16 referencias según [ADR-026](../decisions/ADR-026.md). Cada entrada dura una vuelta completa, incluso si la ranura está vacía. La reproducción vuelve a la primera entrada. Main prepara un snapshot de capacidad fija, publica el comienzo y solo puede reutilizarlo después de que audio publique el estado inactivo. Una segunda publicación mientras está ocupado se rechaza. El callback cambia de entrada al final de la vuelta y conserva la fracción de frame en Q32 entre tempos. Abrir otro kit sustituye la cadena de la sesión por la suya.

## Cambio de patrón en vivo (DESK-37)

Con el transporte en marcha, la última elección de PTN antes de la barra de compás es la que entra; volver al patrón que suena cancela el cambio. AudioOutput usa tres ranuras de patrón. El callback reclama el envío al principio de cada bloque y lo guarda como cambio en cola, de modo que main puede publicar otro en una ranura libre (ni activa ni en cola) que lo sustituye. Main lee la ranura en cola antes que la activa; el callback publica la activa antes de vaciar la cola. La cancelación es un indicador que el callback consume antes de liberar el envío, y main no envía mientras está pendiente. Si la barra llega antes que la cancelación, main lee la identidad del patrón activo y vuelve a encolar la elección del cursor. Todo el trabajo del callback es acotado y sin asignaciones.

## Cadena guardada con el kit (DESK-36)

Según [ADR-028](../decisions/ADR-028.md), el archivo opcional `song` de la generación empieza con `pocket-lofi-song 1` y contiene una referencia `PTN01`–`PTN16` por línea, 1–16 entradas, con repeticiones y salto de línea final. Una cadena vacía no escribe el archivo y un kit sin `song` abre con la cadena vacía. El lector limita el archivo a 256 bytes y rechaza versiones desconocidas, líneas sin salto final, referencias fuera de rango o con otro formato, entradas de más y enlaces simbólicos; en ese caso el kit no se abre. El escritor valida la cadena antes de crear el destino y publica `song` junto con el resto de la generación. Start sigue siendo necesario para reproducir SONG.

Pendientes: arreglo persistente, compensación de la latencia de entrada y escucha humana.

## Protocolo de medición de latencia (DESK-34)

- Registrar equipo, firmware o sistema operativo, backend SDL2, frecuencia y tamaño de bloque negociados, ruta de salida y dispositivo de entrada. Medir teclado y controles integrados por separado.
- Para latencia física, grabar en el mismo reloj una señal del contacto del botón y la salida de audio de un pad con ataque conocido. Registrar al menos 30 pulsaciones por configuración, en reposo y con SEQ/UI activos. Reportar mediana, p95 y rango en frames y milisegundos. Si falta la señal de contacto, dejar la medición física pendiente.
- Para acotar el retraso de software, usa la sonda en Perform. Correlaciona cada evento leído por main con el identificador del disparo y el frame absoluto de aplicación. Registra el tamaño de bloque negociado y repite las mediciones para las configuraciones disponibles.
- Comparar el golpe grabado con Q 0 % frente a la referencia. Separar el retraso de entrada hasta la aplicación del trigger del retraso posterior de salida. Usar la evidencia para proponer compensación únicamente en la posición musical grabada. Incluir pruebas de vuelta del patrón, Q 0/50/100 y de cero compensación antes de activar cualquier ajuste.

### Analizar una captura de latencia física

Graba un WAV PCM16 estéreo con ambos canales en el mismo reloj. Coloca el contacto del botón en el canal izquierdo y la salida del pad en el derecho. Usa un sonido corto con ataque definido, sin secuencia de fondo. Deja silencio al inicio y al final, y separa las pulsaciones por más que la ventana de búsqueda. Con los valores por defecto, deja más de 100 ms entre pulsaciones y después de la última.

```sh
python3 tools/measure_latency.py captura.wav
```

El analizador detecta el primer cruce de umbral de cada canal tras un intervalo por debajo de la mitad de ese umbral. Por defecto, exige 5 ms de reposo y busca el ataque desde el frame del contacto hasta 100 ms después. `--contact-level` y `--audio-level` permiten fijar umbrales como fracciones de la escala completa. Registra los umbrales usados con cada captura. `--quiet-ms` y `--max-ms` ajustan el reposo y la ventana.

El informe muestra cada par, la mediana, el p95 por rango más próximo y el mínimo y máximo en frames y milisegundos. Un ataque sin pareja, una ventana incompleta o ambigua, o menos de 30 pares se reportan con estado de salida 1. Las estadísticas de una captura rechazada solo describen el subconjunto válido. Un archivo inválido da estado 2. `--min-hits` permite analizar capturas cortas de ensayo; el protocolo de medición sigue pidiendo al menos 30 pulsaciones.

### Medir el trayecto de software

```sh
./build/desktop-release/pocket-lofi --perform-dev --latency-probe 2> latencia-software.txt
```

Realiza una sesión por dispositivo y condición. Dispara desde Perform y cierra la ventana tras la última pulsación. El reporte incluye backend, frecuencia, bloque, fuente, ID y frame absoluto de aplicación. `observed_upper_ms` mide desde que main lee el evento SDL hasta que lee el acuse del callback. Es una cota superior del tramo entre ambos hilos. Incluye la espera hasta que main vuelve a consultar la cola, cuyo sondeo solicita 1 ms cuando hay acuses pendientes. El tiempo previo al evento SDL y la salida del dispositivo se miden con la captura física.

El callback registra solo disparos marcados y usa una cola SPSC de 256 entradas. La cola llena descarta el acuse y lo cuenta. Main reserva 1 024 resultados y escribe al cerrar. Repite la sesión si hay descartes, acuses sin observar o disparos rechazados.

## Compensación de posición de REC (DESK-35)

El motor aplica el ajuste de [ADR-027](../decisions/ADR-027.md) antes de cuantizar. Convierte un ajuste de sesión en milisegundos a frames usando la frecuencia negociada. El reloj consulta ese frame anterior dentro del tramo de tempo y patrón vigente. Una vuelta normal se puede cruzar; un cambio de ancla acota el retroceso. Cada golpe lleva la ranura y la generación del kit que recibió el evento. Main descarta acuses de generaciones anteriores al abrir otro kit.

El ajuste permanece en cero en la aplicación. El valor configurable y su rango quedan pendientes de calibración.

Pruebas: una hora sin deriva superior a un frame respecto a referencia a tempo fijo, eventos en límites de bloque, swing 50/57/60%, cuantización 0/50/100%, loop y offsets negativos, cambio de tempo/patrón, simultaneidad y grabación. Definir política de eventos tardíos y compensación de entrada medida.

## Note repeat (ROLL, SMP-02)

Según [ADR-037](../decisions/ADR-037.md). Select+Abajo (Shift+Abajo) en Perform recorre ROLL OFF → 1/8 → 1/16 → 1/32 y la cabecera muestra `ROLL 1/16`. El modo se aplica a las pulsaciones siguientes; ROLL OFF detiene todas las repeticiones en el bloque siguiente.

- **Pulsación.** Suena enseguida, como siempre. Mientras se mantiene, el pad repite con velocity 100. Solo la liberación de la pulsación que empezó el roll lo detiene (se compara el identificador del trigger).
- **Con el transporte en marcha.** Las repeticiones caen en la rejilla del secuenciador, con el swing del patrón en las semicorcheas impares. `SequencerClock::gridFrameFrom(from, división, swing)` da el primer frame de rejilla en o después de `from`, con el mismo cálculo de swing que `playTime`, y omite las líneas anteriores al ancla de tempo.
- **Salto de media división.** La primera repetición se salta una línea que esté a menos de media división de la pulsación, para que un golpe justo antes de la línea no haga flam.
- **Parado.** Sigue una rejilla libre desde la pulsación al tempo del patrón: la repetición k cae en `ancla + floor(k·n/d)`, con `n = ticks·rate·60` y `d = bpm·960`. Se calcula desde k, así que no deriva.
- **Reanclaje.** Si el transporte arranca o para con un pad mantenido, `NoteRepeat::rebase` mueve el ancla al frame actual del nuevo dominio (reloj o dispositivo) sin un golpe extra.
- **Callback.** Todo ocurre en audio con exactitud de frame: el bloque se parte en la repetición más próxima, se renderiza hasta ella y se dispara. El estado es fijo (`NoteRepeat`, 64 pads), sin heap ni locks, y el bucle está acotado a 4 × 64 repeticiones por bloque.
- **Grabación.** Con REC armado, las repeticiones se graban como golpes en vivo. Con el transporte en marcha también van al historial de RECALL.

Probado (`core.sampler`, `audio.sampler`): rejilla con y sin swing contra el frame en que el secuenciador toca el mismo golpe, salto de media división, liberación con otro identificador, pads fuera de rango, 1000 repeticiones libres a 97 BPM y 44,1 kHz sin deriva, reanclaje y, con el driver dummy, repeticiones a una semicorchea exacta (±1 frame), nada después de soltar y corte con ROLL OFF.

## RECALL: grabación retroactiva (SMP-02)

Según [ADR-036](../decisions/ADR-036.md).

- **Historial en audio.** Con el transporte en marcha (no en SONG), el callback publica cada golpe que aplica, en vivo o repetido por ROLL, esté o no armado REC. Usa una cola SPSC propia de 256 entradas (`popHistory`); si se llena, el golpe se descarta y se cuenta (`droppedHistory`). Cada entrada lleva pad, velocity, posición dentro del patrón, identidad del patrón (generación × 16 + ranura) y frame del dispositivo, que no se reinicia con el transporte, así que las pasadas de dos arranques distintos no se mezclan.
- **Anillo en main.** `HitHistory` (`src/core/hit_history.hpp`) guarda los últimos 512 golpes sin asignar memoria y descarta los de otra generación del proyecto.
- **Recuperar.** El campo RECALL va después de CLEAR en el ciclo de X (teclado I) de SEQ; A (teclado L) inserta la **última pasada** del patrón editado: el golpe más reciente con esa identidad y los que quedan a menos de una pasada (`patternPassFrames`) antes que él. Se cuantizan con `quantizeHit` y el Q del patrón, como si REC hubiera estado activo. Los golpes que ya estaban no se duplican; si el patrón se llena, se avisa.

Probado: última pasada, otra identidad, sin duplicados, patrón lleno, capacidad del anillo, la tecla A en RECALL, nada con el transporte parado y pad, velocity e identidad del historial.

## Fase de pulso para DJFX

`SequencerClock::framesSinceGrid(división)` devuelve los frames desde la última línea recta de esa división en el frame actual, o 0 con el transporte parado. El callback lo calcula al principio de cada bloque con la negra y lo pasa al master como `sinceBeat` para HALF TIME y RPT ([ADR-038](../decisions/ADR-038.md), DSP.md).

## Limitación conocida: ROLL 1/32 grabado

`Pattern::insert` rechaza el mismo pad en el mismo tick. Con REC o RECALL, la cuantización hacia la semicorchea puede juntar dos repeticiones de ROLL 1/32 en el mismo tick, y se pierde la mitad (ADR-036, ADR-037).

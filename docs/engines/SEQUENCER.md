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

Pendientes: cadenas de patrones, canción, copiar/vaciar patrones, compensación de la latencia de entrada y escucha humana.

Pruebas: una hora sin deriva superior a un frame respecto a referencia a tempo fijo, eventos en límites de bloque, swing 50/57/60%, cuantización 0/50/100%, loop y offsets negativos, cambio de tempo/patrón, simultaneidad y grabación. Definir política de eventos tardíos y compensación de entrada medida.

# Hybrid Mixer y resampling
Voz → perfil → canal de pad (64 lógicos) → dry o buses A/B/C → suma estéreo → master DSP → gain/limiter → salida. Dos slots por bus y master propuestos. Aux returns posteriores; prohibir ciclos en grafo inicial. Pan de potencia constante como candidato, gain dB a lineal, headroom interno float. Mute/solo y parámetros suavizados; medidores peak/RMS fuera de ruta crítica. Definir política solo/mute y taps pre/post explícitos antes de implementar.

Captura desde pad, bus o master, ring buffer acotado, escritura WAV por worker. Overflow: detener captura y notificar, nunca bloquear audio. Preview independiente, excluido de export/resample por defecto. Export offline mediante mismo motor con estado aislado, semilla y duración/tails definidos; no avanzar transporte activo. Skip-back 30s objetivo posterior; USB audio/MIDI dependen de hardware.

Pruebas: suma, pan, mute/solo, rutas, bypass, clipping, taps exactos, export determinista, overflow y aislamiento preview.

Estado (MX-01, 2026-12-01): canales por pad en `src/core/mixer.hpp`. Volumen de −48 a +6 dB, pan de L50 a R50, mute y solo.
- **Política aprobada por el usuario:** un pad en mute nunca suena. Mientras haya algún solo, solo suenan los pads en solo que no estén en mute.
- **Pan:** de potencia constante, normalizado para que el centro sea unidad (el nivel previo al mixer). Al extremo, +3 dB en un lado y silencio exacto en el otro. 0 dB y el centro dan ganancia exactamente 1, así que los canales por defecto no cambian ninguna muestra.
- **Tap:** las ganancias se aplican en `PadVoices` a cada voz de pad, tras velocity y fundidos y antes de la suma estéreo y del master (pre-FX). El preview no pasa por el mixer.
- **Suavizado:** los cambios se deslizan en 10 ms mientras el pad suena y se aplican de golpe en silencio.
- **Publicación:** main publica los 64 canales en 16 palabras con un seqlock (`src/core/seqlock.hpp`), que también usan los FX del master.
- **Persistencia:** los canales se guardan con el kit según ADR-030 (archivo `mixer`, kit v7, MX-02); un kit sin `mixer` abre con canales neutros.
- **Pendientes:** buses A/B/C, envíos, medidores, captura/resample y exportación.

Exportación (EX-01, 2026-12-01; decisiones del usuario: SONG o patrón, una vuelta más la cola, PCM 16 bits con dither, F3 en Projects sin sobrescribir).
- **Motor aislado.** `src/audio/beat_export.cpp` renderiza fuera de tiempo real en el hilo de la biblioteca, con voces, reloj y cadena master propios: no toca el transporte ni el callback.
- **Qué se exporta.** Si SONG tiene entradas, la cadena completa; si no, el patrón editado en SEQ. La vuelta se corta en la frontera exacta que calcula el reloj, sin incluir el downbeat de la siguiente.
- **Cola.** Sigue hasta 250 ms seguidos por debajo de medio LSB de 16 bits, con un máximo de 10 s. Si se alcanza el máximo (loop, crackle o hiss), termina con un fundido de 10 ms.
- **Formato.** WAV PCM 16 bits estéreo a la frecuencia de la sesión (48 kHz en desktop), con dither TPDF de semilla fija. El silencio digital queda en cero y el resultado es determinista.
- **Escritura.** La vuelta se escribe por bloques a un temporal oculto en `exports/` (solo la cola se guarda en memoria) y se renombra al primer nombre libre: `NOMBRE.wav`, `NOMBRE-2.wav`…`NOMBRE-99.wav`.
- **Mezcla.** Los canales, los FX y el ruido de semilla fija entran igual que en vivo. El preview no se exporta.

Medidores (ME-01, 2026-12-01). `src/core/loudness.hpp` implementa la ponderación K de BS.1770-4 para cualquier frecuencia (a 48 kHz reproduce los coeficientes de la norma), `LevelMeter` y `integratedLufs`.
- **Audio.** Tras la cadena master, el callback mide por bloque el pico L/R, la energía ponderada K y la menor ganancia del limitador. Lo envía en un `MeterBlock` por una cola SPSC de 256; si se llena, descarta y cuenta, nunca bloquea.
- **Main.** Integra buckets de 100 ms: momentáneo (400 ms) y corto plazo (3 s) en LUFS. El pico cae 20 dB/s y la marca de pico retenido dura 2 s. LIM se enciende durante 1 s tras actuar el limitador. El tiempo sale de los frames, no del reloj.
- **Pantalla.** Barras L/R de −48 a 0 dBFS (color de acento por encima de −6 dBFS), marca de pico, «S» con el LUFS de corto plazo y LIM. Están en la cabecera de MIX y al pie de FX; esas páginas refrescan a unos 60 Hz.
- **Exportación.** Mide la sonoridad integrada de exactamente lo escrito y la muestra al terminar.
- **Pendientes.** Medidores por pad y por bus, y medidor integrado de sesión.

Corte de graves y campos (MX-03, ADR-031, 2026-12-01).
- **Corte por pad.** Pasa-altos SVF de 12 dB/oct (Q 0,707) en la voz, antes de volumen y pan. Frecuencias: apagado, 30, 40, 60, 80, 100, 120, 150, 200, 250, 300, 400, 500, 600 y 800 Hz. Al encender o apagar hace un fundido de 10 ms y la frecuencia se desliza; con el corte apagado la voz es bit-exacta.
- **Campos en MIX.** Y cambia el campo VOL → PAN → CUT. Las flechas ajustan fino (1 dB, 5 de pan, 1 paso) y L2/R2 grueso (6 dB, 25, 3 pasos).
- **Kit.** El archivo `mixer` pasa a la versión 2 (cinco campos) solo si algún pad usa el corte.
- **Publicación.** El seqlock del mixer usa 32 palabras, dos pads por palabra.

Buses, resample y medidores por pad (BS-01, RS-01 y MT-02, 2026-12-01).
- **Buses (ADR-033).** Pads ruteados a A/B/C; cada bus tiene VOL, FILTER, DRIVE y mute, y se procesa en `PadVoices` antes del master. Vista BUSES en MIX (quinta vista de L1/R1) y `mixer` versión 3.
- **Resample.** En RECORD (FILE → F1), A/L graba hasta 5 s de la salida del master, con FX. El audio copia cada bloque a un anillo SPSC de 2¹⁸ floats reservado en `open`; si main no lo vacía a tiempo, la captura se detiene y se avisa, nunca bloquea. Main reúne la captura y la biblioteca la guarda como `samples/REC-NNN.wav` (PCM16 con dither, nombre libre, rename) y la asigna al pad seleccionado.
- **Medidores por pad.** Pico de cada pad antes de buses y master, por `MeterBlock`; línea de nivel bajo la barra de volumen de cada fila de MIX.
- **Pendientes posteriores (no del gate 0.5).** Captura desde un pad o un bus suelto y export de stems. El skip-back de 30 s del master se resolvió en SMP-02 (ADR-036, SAMPLER.md).

Ducking por sidechain (SMP-02, [ADR-039](../decisions/ADR-039.md), 2026-12-02). Un pad clave baja los buses para el «pumping» lo-fi. Es un seguidor de disparo, no un compresor por nivel: depende de los golpes del pad clave, no del volumen, y no reacciona a material externo.
- **DUCK por bus.** Cuarta columna de la vista BUSES, después de VOL, FILTER y DRIVE: la profundidad de 0 a 100 %, en pasos de 10 (flechas y L2/R2).
- **Fila SIDECHAIN.** Va después de los buses A/B/C. Arriba desde el bus A llega a ella y Abajo vuelve al bus A. Y alterna entre sus dos campos:
  - **KEY:** el pad que dispara, OFF o A01–D16. Izquierda/Derecha mueven un pad y L2/R2 un banco; OFF queda antes de A01.
  - **REL:** la liberación, 60, 100, 150, 200, 250, 300, 400 o 500 ms (200 por defecto).
  - A y X no hacen nada en esta fila.
- **Envolvente** (en `PadVoices`, sin heap): cada golpe que suena en el pad clave inicia un ataque lineal de 2 ms hacia 1; después decae linealmente a 0 en el tiempo de REL. Cada bus multiplica su ganancia por `1 − profundidad × envolvente`. Solo avanza mientras hay pads en buses; sin ellos, el pad clave no la inicia.
- **Publicación.** El seqlock del mixer pasa a **34 palabras**: 32 de pads (dos por palabra), una de buses y una de ducking. La de ducking lleva las profundidades A/B/C en 7 bits cada una (bits 0, 7 y 14), la clave + 1 en 7 bits desde el bit 21 (0 = sin clave), el índice de la liberación en 3 bits desde el bit 28 y los bits 31–63 a cero. Se rechazan palabras con el bit 31 o el 63 activos, clave 64 o profundidad 101.
- **Persistencia.** Archivo `mixer` versión 4: la versión 3 más una última línea `DUCK CLAVE|- LIBERACION A B C`, por ejemplo `DUCK A01 150 60 0 100`. Solo se escribe si el ducking no es neutro (sin clave, 200 ms y profundidades a 0); si no, se mantiene la versión 3, 2 o 1. Las líneas BUS no repiten la profundidad. Reglas de rechazo en PROJECT_FORMAT.md.
- **Probado.** Ida y vuelta de la palabra, las ocho liberaciones, valores y palabras inválidos; ataque a silencio en unos 2 ms, mitad del nivel a mitad de la liberación, recuperación exacta, monotonía sin heap y profundidad del 50 %; sin efecto sin clave, con otra clave, sin profundidad o sin pads en buses; texto v4 exacto, ida y vuelta con el kit y nueve rechazos; y en `ui.mix_input`, el campo DUCK y la fila SIDECHAIN.

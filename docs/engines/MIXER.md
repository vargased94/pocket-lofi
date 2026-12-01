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
- **Pendientes posteriores (no del gate 0.5).** Captura desde un pad o un bus suelto, skip-back de 30 s y export de stems.

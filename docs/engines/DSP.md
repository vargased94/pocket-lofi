# Hybrid FX
DSP original inspirado en vinilo/cassette y performance SP-404. Interfaz prepare(rate,maxBlock), reset, process(L,R,n), setParameter(id,value), latencyFrames. Prepare fuera de audio; process y parámetros noexcept, acotados, sin heap. Suavizado, bypass sin clic, protección NaN/Inf, estados por instancia, semilla de ruido controlable para pruebas.

Vinyl: HP/LP, saturación suave, compresión envelope attack/release, modulación de delay fraccionario wow/flutter, ruido y pops filtrados, mezcla y nivel. Cassette: hiss, saturación, pérdida de agudos, modulación. Compresor: threshold, ratio, attack/release, knee, makeup. Filtro resonante: cutoff/Q acotados; bitcrusher: cuantización y sample hold; delay: feedback estable y mezcla; reverb ligera; DJFX: ring buffer preasignado, retrigger/reverse. Isolator y limiter. Orden, rangos y presets exactos pendientes de pruebas auditivas. No copiar algoritmos Roland. Time stretch posterior.

Pruebas: impulso, seno, respuesta de filtro, curva compresor, feedback extremo, bypass, silencio, ruido determinista, bloques variables, latencia declarada, CPU por efecto. Comparar auditivamente con referencias legales, no exigir igualdad propietaria.

Estado (FX-01, 2026-12-01): `src/core/master_fx.hpp` implementa la cadena master bitcrusher → filtro resonante pasa-bajos TPT/SVF → gain → limitador de picos (ataque instantáneo, release 100 ms, techo 0 dBFS, latencia 0) → clamp. `process` recibe L y R con un paso (`stride` 2 para el buffer intercalado de SDL). Parámetros enteros acotados; los cambios y bypass se funden en 10 ms y llegan exactos a su destino, de modo que los valores por defecto no alteran ninguna muestra. Sin ruido aleatorio en este incremento. Pendientes: Vinyl, Cassette, compresor, delay, reverb, slots por bus y medición de CPU por efecto en la consola.

Estado (FX-02, 2026-12-01): `src/core/dusty_fx.hpp` añade, antes del crusher, VINYL (pasa-altos 20–150 Hz y pasa-bajos 18–5,4 kHz de un polo, saturación racional y compresor enlazado en estéreo con ataque 5 ms, release 120 ms, umbral −6…−20 dB, ratio 1…4 y makeup de la mitad de la reducción a fondo de escala), TAPE (saturación con bias y su desplazamiento restado, pérdida de agudos 16–4 kHz), WOW (0,55 Hz hasta 1,5 ms y 6,3 Hz hasta 0,12 ms sobre una línea de retardo con lectura Hermite; latencia igual al centro de la línea, 81 frames a 48 kHz, declarada solo mientras está activa), CRACKLE (ruido 300 Hz–5 kHz y hasta ~10 pops/s) y HISS (ruido con pasa-altos a 1,5 kHz). Vinyl y Cassette comparten la etapa de wow/flutter. Ruido xorshift32 con semilla (`MasterFx::setSeed`); `reset` lo reinicia. Coeficientes recalculados cada 16 frames contados entre bloques: el resultado no depende de la partición. Coste en macOS arm64 con todo activo: 0,21 % de tiempo real; falta la medición en la consola.

Estado (FX-03, 2026-12-01): `src/core/space_fx.hpp` añade los envíos DELAY (10 ms–1 s; feedback 0–90 % por pasa-altos 100 Hz, pasa-bajos 4,5 kHz y saturación, con la muestra escrita acotada a ±1; el cambio de tiempo se desliza con velocidad de lectura entre 0,5× y 1,5×) y VERB (FDN de cuatro líneas con matriz Hadamard, amortiguación a 5 kHz y dos difusores allpass; SIZE fija un T60 de 0,3 a 4 s). Van antes de Vinyl/Tape, así las colas reciben el color lo-fi pero el crackle no se reverbera. No añaden latencia a la señal seca. Coste con todo activo en macOS arm64: 0,29 % de tiempo real. Pendientes: delay sincronizado al BPM, DJFX (retrigger/reverse), isolator, presets y medición en la consola.

Persistencia (FX-04, ADR-029): los ajustes del master se guardan con el kit en el archivo `fx` (kit v6) y se restauran al abrirlo; un kit sin `fx` abre con los efectos apagados.

Estado (FX-05 y FX-06, 2026-12-01).
- **Delay.** SYNC (OFF, 1/32 … 1BAR, con tresillos y puntillos) fija TIME desde el BPM que suena, con un máximo de 1 s por la línea.
- **Isolator.** Tres bandas con cruces Linkwitz-Riley de 4.º orden a 250 Hz y 2,5 kHz (24 dB/oct), de −24 dB (KILL) a +6 dB. Va antes del gain y se funde con la señal seca porque la suma desplaza la fase. Con todas las bandas a 0 dB se omite (bit-exacto).
- **DJFX.** STUTTER 1/4, 1/8, 1/16 o 1/32, o REVERSE, sobre un anillo de 2 s reservado en `prepare`. Graba mientras está inactivo, se congela al activarse y se funde 5 ms al entrar y salir. Es momentáneo (X en FX) y va al principio de la cadena, así que las colas lo recogen.
- **Presets.** Cinco de fábrica y cuatro de usuario.
- **Limitador.** Envolvente en double, porque en float no volvía a 1.

Estado (SMP-02, [ADR-038](../decisions/ADR-038.md), 2026-12-02): DJFX de interpretación.
- **Rango.** El campo DJFX pasa de 0–5 a **0–10**. En la segunda palabra del seqlock del master ocupa 4 bits desde el bit 57 (antes 3, así que las palabras anteriores siguen desempaquetándose) y los bits 61–63 deben ser cero. En el archivo `fx` es la clave `djfx` de la versión 2.
- **Modos nuevos.** Implementaciones propias en `DjfxStage` (`src/core/dj_fx.hpp`), sobre el mismo anillo de 2 s; no hay memoria nueva. Son momentáneos (X en FX), con el fundido de 5 ms al entrar y salir. El pulso es la negra al BPM que suena, acotado a 30–300.

| Modo | Nombre | Comportamiento |
|---|---|---|
| 6 | TAPE STOP | Sigue grabando. Lee desde el frame más nuevo con una velocidad que cae linealmente de 1 a 0 en un pulso, y luego silencio. Interpolación lineal. |
| 7 | HALF TIME | Sigue grabando. Cada pulso se reproduce a media velocidad (una octava abajo) desde el audio más nuevo, y se reinicia en cada línea de pulso. El primer ciclo termina en la siguiente línea del transporte (si quedan menos de 128 frames, en la otra). Bordes de 32 frames. |
| 8–10 | RPT 1/4, 1/8, 1/16 | Beat repeat cuantizado. El bucle empieza en la última línea de su división; el resto de la división suena en vivo mientras se graba, con un borde de 32 frames hacia la primera repetición, y después se repite con bordes de 32 frames. |

- **Fase (`sinceBeat`).** El callback calcula al principio de cada bloque los frames desde la última línea de negra recta con `SequencerClock::framesSinceGrid` y los pasa con `MasterFx::setBeatPhase`. RPT usa ese valor módulo su división, limitado a lo ya grabado. Con el transporte parado vale 0 y los modos funcionan desde el instante de la pulsación.
- **Compatibilidad.** Los builds anteriores rechazan `djfx` de 6 a 10 y la palabra con esos valores; los kits con modos 0–5 no cambian. Las pruebas que fijaban el rango anterior cambiaron (`core.master_fx`, `audio.tone`): `djfx 6` y el valor 7 en la palabra pasan a ser válidos, y se prueban 11 y 15 como inválidos.
- **Probado** (`core.sampler`): tape stop monótono hasta el silencio y sin heap; half time con valores exactos de lectura y reinicio en el pulso, también con fase; RPT 1/8 con valores exactos del bucle; repeticiones sin grabación previa finitas y de vuelta al reposo; empaquetado de 0–10 y rechazo de 11.
- **Pendiente.** Escuchar en la RG35XX Pro que half time y tape stop no producen clics audibles.

Ducking (SMP-02, [ADR-039](../decisions/ADR-039.md)). No es un efecto del master: es una envolvente por disparo en `PadVoices` que multiplica la ganancia de los buses A/B/C por `1 − profundidad × envolvente`, con ataque lineal de 2 ms y liberación lineal de 60 a 500 ms. Detalle en SAMPLER.md y MIXER.md.

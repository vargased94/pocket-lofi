# Samplers de referencia: SP-404MKII y MPC Sample

Fecha: 2026-12-02. Análisis «de sala limpia» para orientar el roadmap de Pocket Lo-Fi.

## Método y límites

- **Firmwares.** Eduardo proporcionó los firmwares oficiales (`sp404mk2_sys_v552.zip` y `MPC Sample 1.4.0 Updater.app.zip`). Solo se inspeccionó lo externo: la lista de archivos, los metadatos de texto del actualizador y los primeros bytes de cada imagen para saber de qué tipo es.
- **No se ejecutó, desensambló ni descompiló código.** Las licencias de los fabricantes lo restringen y AGENTS.md prohíbe copiar DSP propietario a un proyecto MIT.
- **Comportamiento.** Todo lo que se dice sobre funciones viene de documentación pública: manuales, notas de versión y especificaciones (ver Fuentes).
- **Diseño propio.** Las propuestas describen comportamientos. Cualquier implementación será nuestra, con sus pruebas deterministas, y una ADR si toca contratos.

## Lo que muestran los paquetes

| | SP-404MKII 5.52 | MPC Sample 1.4.0 |
|---|---|---|
| Paquete | Dos binarios: `APP0.bin` (2,3 MB) y `APP1.bin` (2,6 MB) | Actualizador macOS (`com.inmusic.sas2`) con `Update.img` de 243 MB |
| Cabecera | `App1_Main`, `2026/06/12`, `5.520001`; APP1 empieza directamente con instrucciones ARM Thumb | Contenedor `AZ0x` con una entrada `SNAPSHOT` |
| Lectura | Firmware pequeño sin sistema operativo general, típico de un microcontrolador o DSP dedicado | Imagen completa de un sistema embebido grande, de la familia de los equipos MPC |
| Modo de actualización | — | Encender con CHOP + MUTE + SAMPLE SELECT y conectar por USB; no se permite con batería |

**Consecuencia para nosotros.** El SP-404MKII consigue su latencia y su estabilidad con firmware dedicado. El MPC Sample, como Pocket Lo-Fi en muOS, corre sobre un sistema completo, donde mandan la planificación de hilos, el gobernador de CPU y el disco. El MPC 1.4 avisa de «Disk Too Slow» al recorrer samples largos durante la reproducción. Eso respalda nuestra elección de clips en RAM (ADR-035) y la vigilancia del gobernador y la carga en `tools/analyze_report.py`.

## Comparación por funciones (documentación pública)

| Área | SP-404MKII | MPC Sample | Pocket Lo-Fi hoy |
|---|---|---|---|
| Polifonía | 32 voces | 32 voces estéreo | Una voz por pad, 64 en total |
| Sampleo | 48 kHz; hasta 16 min por sample | Graba a 24 bit y 44,1 kHz; importa 16 y 24 bit a 44,1, 48 y 96 kHz; hasta 20 min | Importa PCM16 de 8 a 192 kHz; hasta 30 s en RAM |
| Captura retroactiva | Skip back: hasta 40 s de la salida | Sequence Recall (MIDI retrospectivo) y Sample Recall | No tenía; ahora skip-back de 30 s y RECALL (ADR-036) |
| Remuestreo | Resample | Resample / Flatten Pad: renderiza un pad con su FX como sample nuevo | Resample de 5 s del master |
| Chop | Tiempo real y automático, detección de BPM | Chop mode, lazy chop, auto-snap, loops, warp y re-pitch; sampleo por umbral y de longitud fija | Manual, cortes equidistantes (SL), pitch, rev, loop, gate y choke; zoom 16× |
| FX | Bus FX 1 y 2, Input FX y Master; en 5.50: sidechain, FILTER+DRIVE, RESONATOR, DELAY, ISOLATOR y DJFX LOOPER | Más de 60 FX en Pad FX, Knob FX, Flex Beat y Color Compressor; SDK de plugins en beta | Cadena master fija (DJFX, delay, verb, vinyl, tape, crackle, hiss, wow, crusher, filtro, isolator, limitador) y buses A/B/C con VOL/FILTER/DRIVE |
| Interpretación | Roll / sub pad, chromatic, DJ mode y looper | Note repeat, 16 Levels con escalas (1.4), FX por pad con la fuerza del golpe | Pads Y/X/B/A en grupos, REC en vivo y DJFX STUT |
| Secuenciador | Patrones, TR-REC y cadenas | 960 PPQ, swing en tiempo real; auto-play al grabar (1.4) | 960 PPQ, 16 patrones de 1–4 compases, microtiming, SONG y GROOVE |
| Diagnóstico | — | Monitor de CPU y RAM en pantalla (1.4) | Informe de ensayo y analizador fuera de la consola |

## Propuestas para Pocket Lo-Fi

Ordenadas por valor frente a coste. Ninguna cambia la identidad: offline, pixel art y controles físicos. Todas respetan las reglas del callback.

### Prioridad 1: después de aceptar la 1.0 en la consola

1. **Skip-back del master (30 s).**
   - Un anillo preasignado al abrir el dispositivo (10,99 MiB en float32 estéreo a 48 kHz, como prevé SYSTEM.md). El callback solo copia frames al anillo: sin heap ni locks.
   - Una combinación de botones vuelca «lo último que sonó» a un WAV en el worker y lo asigna a un pad.
   - Encaja con el resample que ya existe y con el límite de 30 s de ADR-035. Es lo más valioso para tocar en una portátil: no hay que armar la grabación.
   - Necesita ADR (memoria y nuevo control).
2. **Grabación retroactiva de golpes.**
   - Guardar siempre los últimos N compases de pulsaciones en un buffer acotado de eventos, aunque REC esté apagado, y «recuperarlos» como patrón.
   - Solo son eventos: el coste es mínimo y es determinista.
3. **Note repeat / roll.**
   - Mantener un pad con una combinación repite el golpe en la división elegida (1/8, 1/16, 1/32) y con el swing del patrón, sincronizado al reloj por frames.
   - Encaja con el mando, que no tiene presión.
4. **Importar PCM24.**
   - Tanto el MPC como el Design Kit v1 trabajan en 24 bit; hoy los rechazamos.
   - Es un cambio acotado a `wav_clip.cpp` con pruebas positivas y negativas.

### Prioridad 2

5. **Auto-chop.**
   - Por rejilla (N cortes por compás según el BPM) y por transitorios.
   - El detector de ataques de `tools/e2e_onsets.py` ya está probado como herramienta; habría que portarlo a C++ en el worker. El resultado son regiones (ADR-019), sin copiar el WAV.
6. **Aplanar pad (render offline).**
   - Renderizar un pad con su región, pitch, perfil y envolvente a un WAV nuevo en el worker, más rápido que el tiempo real.
   - Rompe el límite de «un efecto por vez» sin gastar CPU en vivo.
7. **Ducking por sidechain en los buses.**
   - Un seguidor de envolvente con disparo desde un pad o grupo (el bombo) baja un bus o el master: el «pumping» lo-fi.
   - Es un DSP pequeño y nuestro. Toca el formato del mixer: ADR.
8. **Modo cromático / escalas.**
   - Un sample repartido por los 16 pads del banco según una escala, usando el pitch por pad que ya existe (ADR-020). No necesita DSP nuevo.

### Prioridad 3

9. **FX de interpretación sobre la secuencia:** half-time, tape stop y beat repeat cuantizado, como extensión de DJFX.
10. **Monitor de CPU y RAM en SYSTEM**, alimentado por `CallbackLoad` y `residentKilobytes()`, que ya existen (CON-06).
11. **Color o icono por sample** en Perform, dentro de la paleta de cada tema.

### Estado de implementación (SMP-02, 2026-12-02)

Las once propuestas están implementadas y probadas en escritorio y en la VM aarch64, con ADR aprobadas por delegación. Falta la prueba en la consola.

| Propuesta | ADR | Pruebas |
|---|---|---|
| 1. Skip-back de 30 s | [ADR-036](../decisions/ADR-036.md) | `audio.sampler`, e2e `sampler-features` |
| 2. RECALL de golpes | ADR-036 | `core.sampler`, `audio.sampler`, `perform.pad_input`, e2e |
| 3. Note repeat / ROLL | [ADR-037](../decisions/ADR-037.md) | `core.sampler`, `audio.sampler`, e2e (10 golpes a una semicorchea) |
| 4. PCM24 | ADR-036 | `audio.sampler` |
| 5. Auto-chop (rejilla y HITS) | [ADR-038](../decisions/ADR-038.md) | `core.sampler`, `chop.editor` |
| 6. Aplanar pad | ADR-038 | `audio.sampler`, e2e |
| 7. Ducking por sidechain | [ADR-039](../decisions/ADR-039.md) | `core.sampler`, `audio.sampler`, `ui.mix_input` |
| 8. Escalas en Chop | ADR-038 | `core.sampler` |
| 9. DJFX half-time, tape stop y beat repeat | ADR-038 | `core.sampler`, `core.master_fx`, e2e |
| 10. Monitor de CPU y RAM en SYSTEM | ADR-039 | e2e (captura) |
| 11. Color por pad | ADR-039 | `core.sampler`, `audio.sampler` (kit v9), e2e |

### Descartado por ahora

- **SDK de plugins de terceros.** Ejecutar código ajeno en el callback rompe las garantías de tiempo real y de memoria. Se reconsideraría como formato de presets o cadenas, nunca como código.
- **Samples de minutos con streaming desde la SD.** Los dos equipos lo hacen, pero el MPC ya avisa de discos lentos. Para la RG35XX Pro conviene medir primero la SD (CON).
- **Velocity y aftertouch.** El mando no tiene presión. L2/R2 son analógicos y podrían servir de velocity, pero hay que medirlos en la consola (S0-04).

## Fuentes

- [Roland: especificaciones del SP-404MKII (manual de referencia v5.50)](https://static.roland.com/manuals/sp-404mk2_reference_v550/en-US/8010023578592395.html)
- [Roland: actualizaciones del SP-404MKII](https://www.roland.com/global/support/by_product/sp-404mk2/updates_drivers/091d12a6-27a7-43fd-b1bf-ce4332ac09f8/) y [notas de la v5.50](https://tw.roland.com/support/by_product/sp-404mk2/updates_drivers/511064)
- [Synth Anatomy: SP-404MKII 5.5 con side chain](https://synthanatomy.com/2026/04/roland-sp-404mkii-5-5-hardware-sampler-now-with-side-chain-compression.html)
- [Akai: especificaciones técnicas del MPC Sample](https://www.akaipro.com/guides/mpc-sample/technical_specifications.htm), [Pad FX](https://www.akaipro.com/guides/mpc-sample/pad_fx.htm), [Knob FX](https://www.akaipro.com/guides/mpc-sample/knob_fx.htm) y [Flex Beat](https://www.akaipro.com/guides/mpc-sample/flex_beat.htm)
- [Synth Anatomy: MPC Sample 1.4](https://synthanatomy.com/2026/11/akai-mpc-sample-hardware-sampler-inspired-by-the-mpc60-and-mpc3000.html) y [Bedroom Producers Blog: MPC Sample 1.4](https://bedroomproducersblog.com/2026/11/28/akai-professional-mpc-sample-update/)

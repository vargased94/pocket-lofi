# Historial de cambios

## 0.0.1 · Hardware Foundation (en preparación)

### 2026-11-29

- Incorporada la estrategia permanente de selección de modelos y delegación en AGENTS.md.
- Creados PROJECT_STATUS.md, TASKS.md, HANDOFF.md y CHANGELOG.md.
- Registrados inventario del entorno, pruebas preliminares y criterios de aceptación del Sprint 0.
- Ajustada la estrategia para Plus y las recomendaciones por tarea de Sprint 0, con revisión especializada según el riesgo.

- Adoptada la licencia MIT para el repositorio público, según ADR-018.
- Añadido ejecutable C++20 headless, tres presets CMake y dos pruebas CTest, verificados en macOS arm64.
- Añadida ventana SDL2 con grid pixel art, escalado entero y ocho paletas con Amber de respaldo.
- Añadido diagnóstico visual y de terminal para teclado y joystick, con pruebas de pulsaciones simultáneas, releases y desconexión.
- Incorporados perfil de desarrollo 80NB, acciones SDL por posición y modo de diagnóstico RG35XX Pro en desktop.
- Habilitados los eventos del mando sin foco y el registro de desconexiones en el diagnóstico.
- El diagnóstico recuerda la posición de su ventana y muestra qué control probar según la conexión.
- Validado Windows Debug con CMake/CTest 4.4.4, Visual Studio Build Tools 2026/MSVC 19.52 y SDL2 2.32.10: build limpio y 6/6 pruebas CTest aprobadas.
- Pocket Lo-Fi detecta el 80NB como joystick SDL raw, GUID `03009C25C82D00001830000000007700`; falta probar las transiciones físicas para fijar el mapeo.
- En la sesión USB actual no hubo líneas `BUTTON` en stdout ni cambios del evento raw/ejes en pantalla; PnP siguió mostrando el dispositivo iniciado. El usuario reporta que el detector existente sí había funcionado antes por USB en esta PC. El Control Center actual rechaza el modo USB `2dc8:3018` porque solo conecta `057e:2009`; la discrepancia queda pendiente. No se verificó entrada fuera de las apps.
- Corregida la conversión de longitud de buffer `size_t` a `int` en el diagnóstico del GUID, a partir del aviso C4267 de MSVC.
- Añadido el Design Kit v1 completo bajo `Pocket-LoFi-Design-Kit-v1/` para consulta en el repositorio (593 archivos). Su revisión e integración al contenido canónico queda pendiente después de resolver S0-04.

- Actualizado el diagnóstico físico USB en Windows: Control Center verifica botones y ejes; SDL/WGI predeterminado mantiene estados raw espurios en reposo y los otros backends probados no enumeran el mando. S0-04 continúa abierto, sin mapping fijado.
- La pulsación aislada de + en SDL no se distinguió del ruido observado en reposo; se detuvieron las repeticiones físicas sin resultado discriminante.
- Confirmado el camino de teclado físico en el diagnóstico de Windows; L3/R3 no tienen asignación de teclado y quedan pendientes para una prueba con mando funcional.
- Acordado usar teclado en desarrollo desktop y probar controles físicos después con la RG35XX Pro; se descarta el 80BitDo y S0-04 espera la consola.
- Completada S0-05 en Windows: tono SDL2 breve con fades, formato negociado visible y prueba audible confirmada; CTest Debug 7/7.
- Completada S0-06 en Windows desktop: WAV PCM16 sintético generado en memoria, validación RIFF estricta y conversión a float estéreo antes del callback; tecla V. Pruebas de WAV válido, truncado y formato no admitido, silencio final y ausencia de heap; el usuario confirmó reproducción audible. CTest Debug 7/7.

### 2026-11-30

- Añadido DESK-01: modo `--perform-dev` con pads A01–A04, disparo J/I/K/L (Y/X/B/A) y pantalla independiente del diagnóstico. Por ahora los pads comparten el clip sintético y una voz. Añadidas pruebas de mapping, solicitud de clip y smoke de la ventana.

- DESK-02 permite asignar un WAV PCM16 local a A01 desde `--perform-dev --wav FILE`. El dispositivo arranca con ambos clips preparados e inmutables. Se verificaron carga, rechazo, reproducción del buffer y ciclo de audio en macOS arm64.
- Identificado el firmware físico de la RG35XX Pro mediante capturas del 29 de noviembre. MustardOS 2606.0 Andromeda, build `db2a3bd0`.

- DESK-03 añade `--pad ID FILE` para asignar un WAV independiente a cada pad A01–A04 de Perform. Conserva el alias `--wav FILE` de A01.

- DESK-04 añade cuatro voces one-shot simultáneas en Perform. Un disparo repetido reinicia su pad y las demás voces continúan.

- DESK-05 amplía Perform al banco A de 16 pads, con grupos por tap/hold, hasta 16 voces, asignación de WAV al arrancar, temas en Perform y cierre con Esc.

- DESK-06 reduce el bloque de audio solicitado por Perform en escritorio. El diagnóstico conserva su configuración de 512 frames.

- DESK-07 añade guardado y apertura de kits locales de Perform con WAV originales y publicación de una generación inmutable.

- DESK-08 añade cuadrícula de 16 pads, forma de onda del WAV seleccionado y selección silenciosa con flechas en Perform.

- DESK-09 ajusta la UI de Perform a la composición del Design Kit e incorpora tipografía pixel art de 5 × 7.

- DESK-10 usa un atlas incorporado de DejaVu Sans Mono 2.37 para reproducir el peso y la alineación del texto del mockup.

- DESK-11 simula la resolución física de la RG35XX Pro en Perform y renderiza la tipografía a 640 × 480 para evitar duplicar sus píxeles.

- DESK-12 conecta las ocho pestañas principales y añade las primeras vistas de Chop, Seq, FX, Mix, File, Projects y Settings.

- DESK-13 completa las vistas secundarias del Design Kit, añade teclado virtual y reúne las fuentes SVG editables en `design/mockups/`.

- DESK-14 a DESK-16 añaden importación WAV en FILE, guardado y apertura de kits en Projects y bancos A–D. La carga prepara los clips en segundo plano y publica cambios de pad fuera de la ruta de I/O del callback.

- DESK-17 añade el acceso rápido a FILE con Select+L2 y asignación de WAV con cruceta y botones de un controlador SDL mapeado.

- DESK-18 abre el selector dedicado SELECT WAV desde Perform y conserva el acceso general a FILE.

- DESK-19 añade una raíz de datos configurable, restringe SELECT WAV y FILE a samples y guarda kits en la misma raíz.

- DESK-20 vuelve a leer la carpeta de WAV al entrar en SELECT WAV o FILE.
- Verificado en macOS el flujo de guardado y reapertura desde Projects después de reiniciar, con WAV en tres bancos.
- DESK-21 conecta Chop: inicio y fin sobre la onda real, preescucha de la región y asignación a otro pad, que comparte el WAV sin copiarlo ni modificarlo. Controles de cruceta y botones con equivalentes de teclado. El guardado de kits con regiones se rechaza hasta aprobar ADR-019, que queda propuesto.
- DESK-22 guarda y reabre los pads de Chop con el kit v2 aprobado en ADR-019. Cada WAV se escribe una vez y los kits sin Chop conservan el formato anterior.
- DESK-23 añade pitch ±24 semitonos por pad con varispeed Hermite acotado a la región. Se edita en Chop con L2/R2, se oye en la preescucha y se guarda en el kit v3 de ADR-020.
- DESK-24 añade reverse y loop por pad con costura continua, loop que se detiene con la segunda pulsación, lista de parámetros en Chop (STEP, PITCH, REV, LOOP) y kit v4 de ADR-021.
- DESK-25 sustituye la máscara de disparos por una cola SPSC de comandos con releases que nunca se pierden. Añade gate, choke groups 1–16, fundido de 96 frames y pánico al mantener Start/Espacio, con GATE y CHOKE en Chop y kit v5 de ADR-022.
- DESK-26 completa el flujo de Chop con cortes equidistantes asignados a pads consecutivos, preescucha del corte, zoom 1×–16× y undo/redo con Select+Arriba/Abajo.
- DESK-27 añade el primer secuenciador: patrón de 16 pasos con BPM y swing, reloj sin deriva dentro del callback, disparo exacto al frame, vista SEQ conectada, Start corto como play/stop y patrón guardado con el kit (ADR-023).
- DESK-28 añade grabación en vivo con overdub (REC con Select+Start) y cuantización parcial 0–100 %. Corrige el arranque del transporte con un patrón anterior y el golpe doble en la pasada de grabación.
- DESK-29 añade patrones de 1–4 compases y velocity por paso con ganancia lineal, y corrige el lector de ticks para cuatro compases.
- DESK-30 añade microtiming de ±119 ticks con NUDGE, y grabación que lo conserva según Q y cuantiza hacia el paso con swing (ADR-024, `pocket-lofi-pattern 2`).
- DESK-31 añade 16 patrones con cambio en el compás siguiente y archivos `pattern-02`…`pattern-16`. Corrige el cambio que se saltaba los compases alineados al bloque y la cabecera, que mostraba el tempo del patrón editado.
- Chop muestra la onda vacía en un pad sin WAV. Con el paso de un frame o en regiones menores de 1 ms, las posiciones se indican en frames.

- DESK-32 añade COPY y CLEAR en SEQ con confirmaciones y protección de ranuras activas o en cola. Pruebas añadidas, pendientes de ejecutar.
- DESK-33 añade una cadena temporal en SONG con hasta 16 entradas y transiciones al frame. Pruebas de C++ añadidas, pendientes de ejecutar.
- DESK-34 incorpora un analizador de latencia de contacto a salida a partir de WAV estéreo. Cuatro pruebas sintéticas pasaron. Las mediciones físicas siguen pendientes.
- DESK-34 añade `--latency-probe` para registrar el frame de aplicación y la cota del trayecto desde main hasta el acuse de audio. Build y medición pendientes.
- DESK-35 añade el cálculo de compensación antes de cuantizar REC y conserva la identidad del patrón en cada golpe grabado. El ajuste de sesión queda pendiente de calibración.
- Corregido el build roto en `670f7f5`: se elimina una línea residual del callback del tono de diagnóstico. Se actualizan dos pruebas desactualizadas: el mensaje de uso con `--latency-probe` y el ciclo de campos de SEQ con COPY y CLEAR. Debug, release y sanitizers compilan sin advertencias y pasan 12/12.
- DESK-36 guarda y reabre la cadena de SONG con el kit en el archivo opcional `song`, según ADR-028 (aprobada). Projects, `--kit` y `--save-kit` la conservan; los kits anteriores abren con la cadena vacía. Pruebas de ida y vuelta, compatibilidad, rechazo y reproducción tras reabrir; tres presets 12/12.
- DESK-37 corrige el cambio de patrón en vivo: recorrer varios PTN mientras suena hacía sonar un compás del primero elegido. Ahora entra la última elección antes de la barra y volver al patrón que suena cancela el cambio.
- QA-01 añade `pocket-lofi-e2e`, que ejecuta la ventana real con teclas guionizadas y audio a disco, cinco escenarios en `tests/e2e/scenarios`, el analizador `tools/e2e_onsets.py` y el generador de fuzz `tools/e2e_fuzz.py`.
- QA-02 añade un mando virtual SDL al arnés E2E y cuatro escenarios solo con mando.
- DESK-38: el botón Menu equivale a Esc (atrás; desde Perform, salir).
- CON-01: build nativa aarch64 para muOS y port de PortMaster (`packaging/portmaster`). Cambios de portabilidad para GCC 10: paletas en array `constexpr` y buffer de texto de Chop sin truncado posible.
- CON-02: `--audio-frames 128|256|512|1024` pide primero ese bloque de audio en Perform; el lanzador de muOS lo expone como `AUDIO_FRAMES` editable. CTest pasa a 15 pruebas.
- KIT-02: análisis completo del Design Kit v7 en `docs/research/DESIGN_KIT_V7.md`.
- DEMO-01: demos de beat por mando (BEAT, JAZZ, DUSTY) y herramientas en `tools/demo`: descarga verificada de 18 archivos CC0 de VCSL, preparación con cadena lofi (wow/flutter, paso bajo, saturación, 12 bits, 24 kHz, vinilo) y guiones de sesión. Documentado en `docs/user-guide/BEAT_DEMOS.md`.

### 2026-12-01

- FX-01 inicia 0.4 Dusty Circuits con la cadena master `src/core/master_fx.hpp`: bitcrusher (bits 2–16, sample-hold 1–32), filtro resonante pasa-bajos TPT/SVF (cutoff 20 Hz–18,6 kHz, Q 0,707–9,9), gain −24…+12 dB y limitador de picos a 0 dBFS sin latencia. Cambios suavizados en 10 ms, bypass con fundido, NaN/Inf a cero, sin heap en el callback. Con los valores por defecto la salida es idéntica bit a bit a la anterior.
- La página FX deja de ser maqueta: cinco filas editables (BITS, RATE, CUTOFF, RESO, GAIN) publicadas al audio en un atómico empaquetado. Los ajustes no se guardan con el kit todavía.
- Nuevas pruebas `core.master_fx` y `ui.fx_input` (CTest 17/17 en debug, release y ASan/UBSan) y escenario E2E `fx-master.txt`.
- FX-02 añade Vinyl y Cassette en `src/core/dusty_fx.hpp`: VINYL (pasa-altos 20–150 Hz, pérdida de agudos 18–5,4 kHz, saturación suave y compresor con ataque 5 ms/release 120 ms y makeup), CRACKLE (ruido de surco filtrado y pops), TAPE (saturación con bias para armónicos pares y pérdida de agudos 16–4 kHz), HISS y WOW (wow 0,55 Hz y flutter 6,3 Hz por línea de retardo fraccionaria Hermite, compartida por ambos, con latencia declarada de 81 frames a 48 kHz mientras está activa). Ruido xorshift con semilla configurable. La página FX pasa a diez filas con desplazamiento y los ajustes viajan en un atómico de 64 bits.
- `core.master_fx` cubre banda, compresión, armónicos, latencia, impulso, ruido determinista, silencio, fundidos sin clics, bloques variables y heap; nuevo escenario E2E `fx-dusty.txt`. Coste medido en macOS arm64 con todo activo: 0,21 % de tiempo real.
- FX-03 añade delay y reverb como envíos en `src/core/space_fx.hpp`: DELAY (envío), TIME (10 ms–1 s, glide de cinta con velocidad de lectura 0,5×–1,5×) y FDBK (0–90 %, feedback filtrado 100 Hz–4,5 kHz y saturado, acotado a ±1); VERB (envío) y SIZE (T60 0,3–4 s) con una FDN de cuatro líneas, matriz Hadamard, amortiguación a 5 kHz y dos allpass de difusión. El fundido on/off escala la entrada y el retorno, sin clics. Protección de denormales en los lazos. La página FX pasa a quince filas; los ajustes viajan en dos palabras de 64 bits bajo un seqlock.
- Nuevas pruebas de eco exacto en su frame, decaimiento con feedback máximo, glide sin saltos, cola según SIZE (T60), decorrelación, silencio y fundidos; escenario E2E `fx-space.txt`. Coste con todo activo en macOS arm64: 0,29 % de tiempo real.
- ADR-029 aprobada (kit v6 con rechazo explícito en builds anteriores; un kit sin FX abre con los efectos apagados). FX-04 la implementa: `storage::formatFx`, `parseFx` y `loadKitFx`, archivo `fx` con los quince ajustes en orden de cadena, escrito solo si difieren de los valores por defecto, y `format` `pocket-lofi-kit 6` (líneas de pads de v5). Projects, `--kit` y `--save-kit` guardan y restauran los FX; abrir un kit sustituye los FX de la sesión.
- `audio.tone` prueba ida y vuelta, texto exacto, extremos, v6 con pitch/gate/choke, rechazo de 18 textos mal formados, `fx` con formato 5, v6 sin `fx`, enlaces simbólicos y `fx` en un kit sin `format`. Escenarios E2E `fx-save.txt` y `fx-reopen.txt`.
- CON-03: port de PortMaster reconstruido con los FX y ADR-029 (`build/portmaster/pocketlofi.zip`, sha256 `517ede4245a5f33e715901c0bb454ece9ce084d10ec040dfa16ee1b5feaf7c16`). Nuevo `packaging/portmaster/setup-build-machine.sh` (dependencias de archive.debian.org y SDL2 2.32.10 verificada por sha256). `src/core/glibc_compat.hpp` fija `pow`, `exp` y `powf` a GLIBC_2.17, porque los FX habían elevado el requisito a glibc 2.29, y `build-port.sh` falla si el binario pide más de 2.17. Controles de FX en el README del paquete.
- MX-01 inicia 0.5 Pocket Studio con canales por pad: volumen −48…+6 dB, pan de potencia constante con centro unidad, mute y solo (mute gana; con solos solo suenan los pads en solo sin mute). Las ganancias se aplican por voz en `PadVoices` con fundido de 10 ms al sonar. La página MIX es funcional: 16 pads por banco, ocho visibles. Seqlock genérico `SeqlockWords<N>`, que ahora usan también los FX. Canales solo de sesión.
- Nuevas pruebas `core.mixer` (empaquetado, ley de paneo, política, seqlock bajo contención; también limpio con ThreadSanitizer), `ui.mix_input` y la parte de mixer de `audio.tone` (bit-exactitud por defecto, volumen/pan, mute/solo, glide sin heap, preview sin mezclar); escenario E2E `mix-channels.txt`. CTest pasa a 19 pruebas.
- ADR-030 aprobada (kit v7 con rechazo explícito en builds anteriores; también se guardan los canales de pads vacíos). MX-02 la implementa: `formatMixer`, `parseMixer` y `loadKitMixer`, archivo `mixer` con una línea `PAD VOLUMEN PAN ESTADO` por canal no neutro, y `format` `pocket-lofi-kit 7`, que admite también `fx`. `loadKitFx` acepta `fx` en v6 y v7. Projects, `--kit` y `--save-kit` guardan y restauran los canales; abrir un kit sustituye los de la sesión.
- `audio.tone` prueba ida y vuelta, texto exacto, 64 canales con FX en v7, compatibilidad v6, 20 textos mal formados y las reglas de consistencia de versión. Escenarios E2E `mix-save.txt` y `mix-reopen.txt`.
- EX-01: exportar el beat a WAV desde Projects con F3 (R1 en el mando). Render offline aislado (`src/audio/beat_export.*`): SONG si tiene entradas o el patrón de SEQ, una vuelta exacta más la cola de delay/reverb (hasta 10 s, con fundido si se corta), PCM 16 bits estéreo con dither TPDF determinista, escritura por bloques en `exports/` sin sobrescribir (`NOMBRE-2.wav`…). Nueva carpeta de datos `exports/`.
- Nueva prueba `audio.beat_export` (duración exacta de patrón y SONG, golpes en su frame, colas, cola limitada, mute, rechazos, dither, cabecera, numeración y relectura con el cargador de la app) y escenario E2E `export-wav.txt`. CTest pasa a 20 pruebas.
- CON-04: port reconstruido con MX-01, MX-02 y EX-01 (`build/portmaster/pocketlofi.zip`, sha256 `70d19a1cc8328cc6bd75dea9b7a94460b9d3ec4d978f537b393f6e37a3b22128`). CTest 20/20 en aarch64 con GCC 10, binario con GLIBC_2.17 como máximo. El paquete incluye `userdata/exports/` y la lista de prueba en consola suma MIX y exportación.
- ME-01: medidor de nivel del master en MIX y FX: barras L/R con pico retenido, LUFS de corto plazo e indicador LIM. Ponderación K (BS.1770-4) por bloque en el callback, integración en main con buckets de 100 ms. La exportación informa su sonoridad integrada («EXPORTED AA.WAV 2.8S -12.0 LUFS»). F12 en `--perform-dev` guarda una captura BMP en `screenshots/` de la carpeta de datos.
- Nueva prueba `core.loudness` (coeficientes de la norma, −3,01 LUFS de referencia, 44,1 kHz, gating, ventanas, caída, retención y LIM); la exportación comprueba su LUFS contra una medición independiente. Escenario E2E `meter.txt`. CTest pasa a 21 pruebas.
- ADR-031 aprobada (campos en Y). MX-03: corte de graves por pad (12 dB/oct, 30–800 Hz, fundido y deslizamiento sin clics), campos VOL/PAN/CUT en MIX con Y y pasos gruesos en L2/R2 (6 dB, 25 de pan, 3 pasos de corte). `mixer` versión 2 en el kit, escrito solo si hay cortes; la versión 1 sigue abriendo. Los escenarios `mix-channels` y `mix-save` usan los campos nuevos.
- PR-01 (ADR-032, aprobada por delegación del usuario): perfiles de sonido por pad CLEAN, VINTAGE, DIGITAL y ANALOG en la voz, parámetro PRF en Chop con undo y preview, página SOUND PROFILE funcional y kit v8 con la columna del perfil. Nueva prueba `core.sound_profile`; voces y kit v8 en `audio.tone`; escenario `profile.txt`. CTest pasa a 22 pruebas.
- ST-01: página SETTINGS funcional: THEME cambia los ocho temas en vivo y REC OFFSET (0–50 ms, la compensación de DESK-35) se aplica al grabar; ambos se guardan en `DATA/config/settings` (texto validado, escritura con rename) y se cargan al arrancar. `--theme` explícito sigue teniendo prioridad; el arnés E2E acepta `--theme` y sin él usa el guardado. Las capturas F12 no sobrescriben las anteriores. Nueva prueba `ui.app_settings` (CTest 23) y escenario `settings.txt`.
- FX-05: SYNC del delay en 12 divisiones según el BPM que suena (también en la exportación), isolator de 3 bandas con cruces Linkwitz-Riley de 4.º orden a 250 Hz y 2,5 kHz (−24 dB = KILL, fundido con la señal seca) y DJFX momentáneo (STUTTER 1/4–1/32 y REVERSE sobre un anillo de 2 s) mantenido con X/I en FX. La página FX pasa a 20 filas; `fx` versión 2 con cinco claves nuevas, escrita solo si se usan.
- FX-06: página PRESETS con cinco presets de fábrica y cuatro de usuario en `DATA/presets/user-N.fx`.
- Corrección: el limitador del master calculaba su envolvente en float y, tras limitar, se quedaba en ~0,9986 sin volver a 1 (−0,013 dB permanentes y bypass no bit-exacto). Ahora usa double; prueba de regresión añadida.
- Nueva prueba `ui.fx_presets` (CTest 24) y escenario `dj.txt`; los escenarios de FX actualizan sus posiciones de fila.
- BS-01 (ADR-033): buses A/B/C con VOL, FILTER, DRIVE y mute; campo BUS en MIX y vista BUSES; `mixer` versión 3.
- RS-01: resample desde RECORD: captura de la salida del master (hasta 5 s) en un anillo SPSC sin bloqueo, guardado en `samples/REC-NNN.wav` y asignación al pad seleccionado.
- MT-02: medidores por pad en MIX.
- Pruebas: buses (voz y formato), captura real con dispositivo dummy y desbordamiento, guardado de grabaciones, picos por pad; escenario `resample.txt` con capturas. `audio.tone` sube su límite de tiempo a 60 s por las partes en tiempo real.
- NV-01: con el mando, Select+derecha/izquierda abren los enlaces F1/F2 de cada página (Select+abajo es F3 en SETTINGS). Así RECORD, PRESETS, SOUND PROFILE, SONG/GROOVE y SYSTEM/MIDI/POWER son accesibles sin teclado.
- PK-01 (ADR-034): paquetes `.plkit` (ZIP stored propio y estricto, sin dependencias): F4/L1 empaqueta el kit seleccionado en `exports/`; los paquetes de `imports/` aparecen en Projects (PKG) y se importan validados en staging. Nueva prueba `storage.package` (CTest 25).
- RC-01 (ADR-034): autoguardado cada 30 s con cambios, en `recovery/auto-1..3` rotativo; Projects lista y abre los autoguardados (AUTO).
- GR-01: página GROOVE (SEQ, F2) con seis plantillas de swing aplicadas al patrón editado.
- SY-01: páginas SYSTEM, MIDI y POWER con información en vivo (versión, audio negociado, pantalla, batería; MIDI queda fuera de la 1.0).
- PF-01: `perf-bench` mide el peor caso de render por bloque (64 voces con perfil y corte, 3 buses y todos los FX). En macOS arm64 release, 128 frames: p50 3,5 %, p99 3,7 % y máximo 4,6 % del plazo. En la VM Linux aarch64 (OrbStack sobre Apple Silicon, no la consola): p99 3,6 % (128), 3,3 % (256) y 3,4 % (512); un máximo aislado de 36,9 % con 128 frames.
- CON-05: port reconstruido con la 0.9.0 (CTest 25/25 en la VM aarch64, glibc ≤ 2.17); incluye `tools/perf-bench.aarch64` y `userdata/imports/`.
- DOC-01: manual de usuario y lista de aceptación 1.0 en la consola (`docs/user-guide/`). Versión del proyecto 0.9.0.

### 2026-12-02

- Añadido `tools/analyze_report.py`: veredicto del informe de ensayo frente a S0-08, bloques fuera de plazo con página y acción, avisos y gráficas HTML por segundo. Pruebas `tools.analyze_report` y `tools.measure_latency` en CTest cuando hay Python 3.9+ (28/28).
- Revisado el Design Kit v1 (KIT-01) en `docs/research/DESIGN_KIT_V1.md`. La carpeta tiene 577 archivos, no 593: faltan los 16 WAV que lista su manifiesto.
- ADR-035 aprobada e implementada (SMP-01): los WAV pueden durar hasta 30 s (antes 10 s, y en la práctica 5,46 s en estéreo por el límite de 1 MiB). El archivo y el clip convertido pueden ocupar hasta 12 MiB, y la conversión usa un buffer temporal de hasta 48 MiB en el worker. El kit guarda solo el clip, así que los WAV remuestreados ocupan menos memoria que antes.
- Port reconstruido con CON-07 y SMP-01: `build/portmaster/pocketlofi.zip`, sha256 `839cea105c9abbaa05441659c15248fb39bf01036994ac0ebdc36e6c9ac1210a`.
- SMP-02: las once propuestas del análisis de sala limpia del SP-404MKII y el MPC Sample (`docs/research/SAMPLERS_REFERENCIA.md`), con ADR-036 a ADR-039 aprobadas por delegación.
  - PCM24 (también `WAVE_FORMAT_EXTENSIBLE`) con los límites de ADR-035.
  - Skip-back de 30 s del master (anillo de ≈ 11 MiB reservado al abrir el dispositivo, congelación por testigo) a `SKIP-NNN.wav`: Select+Arriba en Perform o X en RECORD.
  - RECALL en SEQ: inserta la última pasada de golpes tocados con PLAY aunque REC esté apagado. Usa el frame del dispositivo; el e2e detectó que el del transporte mezclaba arranques.
  - ROLL 1/8, 1/16 y 1/32 (Select+Abajo) en el callback, con exactitud de frame y swing.
  - Chop: MODE (EQUAL, 1/4, 1/8, 1/16, HITS con detector de ataques propio), KEYS (escalas en 16 pads) y TAG.
  - Aplanar pad (Y en RECORD) a `FLAT-NNN.wav`.
  - DJFX TAPE STOP, HALF TIME y RPT 1/4, 1/8, 1/16 (campo de 4 bits).
  - Ducking por sidechain en los buses (DUCK y fila SIDECHAIN, mixer v4), color de pad (kit v9) y filas AUDIO LOAD y MEMORY en SYSTEM.
  - Pruebas nuevas `core.sampler` y `audio.sampler`; ampliadas `ui.mix_input` y `perform.pad_input`. Expectativas actualizadas por contrato en `core.master_fx`, `audio.tone`, `chop.editor`, `ui.mix_input` y `perform.pad_input`.
  - CTest 30/30 en debug, release y ASan/UBSan (macOS) y en la VM aarch64. E2E `sampler-features` y regresión de seis escenarios: sin NaN ni recortes, analizador PASA.
- Port reconstruido con SMP-02: `build/portmaster/pocketlofi.zip`, 3 470 111 bytes, 36 entradas, sha256 `0fe9c0529223c1c94af8bf97dece42236a7756d1fa76c9ca261f64513bd47070`.
- DEMO-03 v2 (SATIE con las funciones de SMP-02), `tools/demo/session_satie.py`:
  - Sampleos en PCM24.
  - En Chop: TAG por grupo, KEYS PENTA de la nota Si en C01–C16 y MODE HITS de la melodía en D01–D06.
  - FLATTEN de B04.
  - RECALL de una melodía de 12 notas tocada en vivo sobre PTN02.
  - Chops y teclas en el bus A con DUCK 50 % por el bombo (A01, 250 ms).
  - En la SONG: HALF TIME, ROLL 1/16 de hat y TAPE STOP.
  - SKIP-BACK de 30 s a A06 y captura de SYSTEM.
  - Arreglo del guion: Chop tiene tres parámetros más después de ZOOM, así que STEP queda a seis pasos de PROFILE.
  - `pocket-lofi-e2e` admite `down BOTON` / `up BOTON` para mantener un botón durante otros pasos.
  - Ensayo sin ventana con `--audio-frames 1024`: los 12 golpes recuperados, 6 cortes HITS, kit v9, mixer v4, sin NaN, 0 bloques fuera de plazo; analizador PASA.
  - Con bloques de 128 frames, el driver `disk` corre un 14,7 % más rápido que el reloj y RECALL recupera 11 golpes.
- Port reconstruido con SATIE v2 (CTest 30/30 en la VM aarch64): `build/portmaster/pocketlofi.zip`, 4 245 145 bytes, 36 entradas, sha256 `da02719a5f4776fb768af34945181b8a39d5067daaa13e42a7f22c450c7be514`. `ensayo/ensayo.txt` es idéntico a la salida del modo `console`.

- DEMO-03: beat SATIE hecho por mando con digging, chopping, secuencia, FX y ecualización dentro de la app.
  - Fuente: Gymnopédie No. 1 de Satie, interpretada por Robin Alciatore (Musopen), en dominio público en Wikimedia Commons; SHA-1 verificado.
  - Dos sampleos de menos de 10 s, porque la app limita cada WAV a 10 s.
  - Nueve chops en Chop con PITCH −3 y VINTAGE.
  - PTN01, PTN02 (flip de notas), PTN03 (intro) y SONG a 82 BPM.
  - Cadena lofi en FX y cortes de graves, niveles y paneo en MIX.
  - Herramientas: `tools/demo/fetch_satie.sh`, `prep_satie.sh` (reproduce los WAV bit a bit) y `session_satie.py` con modos rehearsal, live y console.
- CON-06: ensayo automático en la consola con informe.
  - `src/audio/callback_load.hpp`: el callback registra su tiempo de render frente al plazo del bloque y el intervalo entre arranques. Usa un histograma de contadores atómicos sin I/O, lock ni heap.
  - `src/ui/session_report.*`: informe con marca de tiempo (pasos, notas, páginas, estados, una línea `SEC` por segundo con carga de audio, frames y memoria, latencia y resumen).
  - `pocket-lofi-e2e` admite `--report`, `--latency-probe`, `--audio-frames` y `--builtin-pad-test`. Con un mando ya abierto, inyecta sus eventos en lugar de usar el mando virtual.
  - Lanzador «Pocket Lo-Fi Ensayo.sh» en el port.
  - Nueva prueba `ui.session_report`.
- Pruebas:
  - CTest 26/26 en debug, release y ASan/UBSan (macOS) y en la VM aarch64.
  - Ensayo `console` sin ventana en macOS y con el binario aarch64 empaquetado en la VM: kit idéntico al de la sesión en vivo.
  - El informe de la VM registró 4 bloques aislados fuera de plazo (driver disk en VM; no es evidencia de la consola).
- Port reconstruido: `build/portmaster/pocketlofi.zip`, sha256 `9368d90b548d39c7001008a7153ccd0d50b6b16b09e6942a583c6ce453d8be6d`.

### 2026-12-03

- README principal reescrito en inglés para el repositorio público: aviso de beta, funciones, inicio rápido, controles, estado por hito y licencia. El README técnico en español se conserva en `README.es.md`.
- Capturas reales en `docs/media/` (Perform, Chop, SEQ, SONG, FX, MIX, los ocho temas, un GIF de recorrido y `social-preview.png` de 1280 × 640) hechas con `pocket-lofi-e2e` sin ventana sobre una copia del kit SATIE, con F12.
- Manuales y guías públicas en inglés como versión principal, con copia en español `NOMBRE.es.md` y enlace de idioma en cada una: MANUAL, WORKFLOW, ACCEPTANCE_1_0, BEAT_DEMOS, VISION, ROADMAP, SYSTEM, TESTING, guía de PortMaster, e2e, design y fuentes. `PORT_README.md` ya estaba en inglés. Las copias en español enlazan entre sí. El README añade la sección Documentation y AGENTS.md la regla de mantener ambas versiones.
- Corregidos al traducir: BEAT_DEMOS decía «tres sesiones» con cuatro demos; `PORT_README.md` daba unos seis minutos de ensayo frente a los 8 de la guía.
- Lanzadores del port (`Pocket Lo-Fi.sh` y `Pocket Lo-Fi Ensayo.sh`): `AUDIO_FRAMES` pasa de 128 a 256 y `CPU_GOVERNOR=performance` pone ese gobernador mientras corre la app y devuelve el anterior al salir. Guarda todos los núcleos antes de escribir (pueden compartir política) y solo toca los que aceptan `performance`; vacío respeta el firmware. Motivo (CON-08): en la RG35XX Pro, 128 frames con schedutil daban p99 64 % y 72 bloques fuera de plazo, 256 con schedutil 63 % y 22, y 256 con performance PASA con p99 12 %, 0 fuera de plazo y 0 underruns. Guía del port, MANUAL, ACCEPTANCE_1_0 y `PORT_README.md` actualizados.
- ADR-040 (aprobada): botones frontales por letra impresa en la RG35XX Pro. En la consola, la A impresa hacía la B de la app y al revés, porque el mapeo SDL de muOS/PortMaster sigue las letras. Nueva opción `--face-buttons positions|labels` (por defecto `positions`) en la app y en `pocket-lofi-e2e`; `labels` intercambia solo A y B de SDL. La traducción vive en `faceAction`/`faceButton` (`src/input/actions.hpp`, sin SDL) y el harness usa la inversa, así que los guiones no cambian. Los lanzadores pasan `FACE_BUTTONS=labels`; `rg35xxpro.json` declara `sdl-gamecontroller-labels` y CMake valida el campo `mapping`. Pruebas: `input.diagnostics` (asserts estáticos de ambos modos, ida y vuelta, parseo y eventos SDL reales), `headless.invalid_face_buttons`, `headless.face_buttons_save_kit` y `ui.perform_face_labels`; `gamepad-save.txt` da el mismo kit y las mismas páginas en ambos modos, con mando virtual y por eventos. CTest 33/33 en debug y con ASan/UBSan.

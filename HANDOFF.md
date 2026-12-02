# Continuidad de desarrollo

## Último incremento

DEMO-03 v2 (2026-12-02): el guion SATIE usa las funciones de SMP-02. El detalle y las mediciones están en `docs/user-guide/BEAT_DEMOS.md` («SATIE v2»).

- **Archivos:**
  - `tools/demo/session_satie.py` (reloj de pasos para colocar HALF TIME, ROLL y TAPE STOP en la SONG);
  - `tools/demo/prep_satie.sh` (PCM24);
  - `tests/e2e/window_driver.cpp` y su README (`down`/`up`);
  - docs del port.
- **Ensayo sin ventana** (`--audio-frames 1024`):
  - estados `RECALLED 12 HITS TO PTN02`, `6 SLICES ASSIGNED TO D01-D06`, `FLATTENED FLAT-001.WAV TO B04` y `RECORDED SKIP-001.WAV TO A06`;
  - kit v9 y mixer v4 con DUCK;
  - analizador PASA. CTest 30/30 en desktop-release.
- **Avisos:**
  - **Driver `disk` con 128 frames.** Va un 14,7 % más rápido que el reloj real, así que el ensayo sin ventana debe usar 1024 frames para RECALL.
  - **Una muestra a 1,0.** Llega al techo del limitador con GAIN +4 dB, que es intencionado. Hay que escucharlo.
  - **Repeticiones en vivo en macOS.** Hay que usar una carpeta de datos nueva: `FLAT-*` y `SKIP-*` se ordenan antes que `satie-*` en SELECT WAV.
- **Pendiente:** escucha humana; el ensayo en la RG35XX Pro (CON-06) con el port nuevo.

## Incremento anterior

SMP-02 / ADR-036 a ADR-039 (2026-12-02), aprobadas por delegación de Eduardo.

- **Qué hay.** Las once propuestas de `docs/research/SAMPLERS_REFERENCIA.md`; la tabla «Estado de implementación» de ese archivo dice qué ADR y qué prueba cubre cada una.
- **Código nuevo:** `src/core/note_repeat.hpp`, `hit_history.hpp` y `onset_detect.hpp`. Cambios en `wav_clip`, `diagnostic_tone` (anillo de skip-back, cola de historial, roll en el callback), `chop_editor`, `mixer`, `dj_fx`, `master_fx`, `perform_kit` (kit v9, mixer v4), `beat_export` (`renderPadOffline`), `desktop_library` (`flattenPad`, prefijo SKIP) y `window.cpp`.
- **Controles cambiados.** Con el mando, Select+Arriba/Abajo eran banco (duplicando Select+Izquierda/Derecha) y ahora son skip-back y ROLL. En el teclado: Shift+Arriba/Abajo.
- **Arreglos que salieron al probar:**
  - el historial usa el frame del dispositivo (el del transporte vuelve a 0 en cada PLAY y RECALL recuperaba 12 golpes en vez de 3);
  - el pad clave no deja un ataque de ducking pendiente si no hay pads en buses;
  - el mensaje de FX del kit menciona el formato 9.
- **Pruebas reales:**
  - CTest 30/30 en desktop-debug, desktop-release y desktop-sanitizers (macOS) y en la VM aarch64.
  - E2E `tests/e2e/scenarios/sampler-features.txt` (release, driver disk):
    - ROLL 1/16 dio 10 golpes en 1,5 s a una semicorchea;
    - `SKIP-001.wav` asignado a A03;
    - «RECALLED 3 HITS TO PTN01»;
    - TAG 3, `FLAT-001.wav`, DK100 y KEY A01 en MIX, DJFX ON y SYSTEM con AUDIO LOAD y MEMORY;
    - sin NaN ni recortes, 0 bloques fuera de plazo, pico de carga 12–19 %;
    - `tools/analyze_report.py` PASA.
  - Regresión e2e: seq-edit, rec-overdub, mix-channels, dj, resample y profile con estado 0 y analizador PASA.
- **Port.** `build/portmaster/pocketlofi.zip`, 3 470 111 bytes, 36 entradas, sha256 `0fe9c0529223c1c94af8bf97dece42236a7756d1fa76c9ca261f64513bd47070`.
- **Pendiente en la consola:**
  - RSS con el anillo (≈ 11 MiB) y dos kits;
  - coste de ROLL 1/32 en varios pads;
  - escucha de half-time, tape stop y ducking;
  - los atajos nuevos con el mando;
  - revisar la ergonomía de MIX: la vista BUSES conserva la fila, así que desde la fila 3 de pads se entra en SIDECHAIN.
- **Limitación conocida.** ROLL 1/32 grabado o recuperado pierde golpes al cuantizar a 1/16, porque el patrón no admite el mismo pad en el mismo tick.

## Incremento previo (SATIE v1 y CON-06)

CON-07, KIT-01 y SMP-01/ADR-035 (2026-12-02).

- **Analizador.** `python3 tools/analyze_report.py ensayos/FECHA-HORA --html analisis.html`.
  - Sale con 0 (PASA), 1 (FALLA) o 2 (INCOMPLETO).
  - Fallos: p99 ≥ 50 %, bloques fuera de plazo (con página y última acción), estado del guion distinto de 0 o pasos sin respuesta de la app.
  - Avisos: duración menor de 30 min, `late` > 0,1 %, frames de más de 16,7 ms, memoria creciente, latencia p95 > 10 ms, gobernador y errores de `log.txt`.
  - Probado con los informes de la Mac (PASA, p99 3 %) y de la VM (FALLA: 4 bloques en PERFORM, SEQ, MIX y SONG).
- **KIT-01.** `docs/research/DESIGN_KIT_V1.md`. El kit tiene 577 archivos (faltan 16 WAV); se registró qué está adoptado, qué es experimental y qué es histórico, más 16 conflictos.
  - Pendientes que tocan archivos vigentes: SYSTEM.md (512 frames), INPUT_UI.md línea 4 (Select + izquierda/derecha y Select + abajo) y `config/defaults/settings.json` (`retainedGenerations` 5 frente a las 3 ranuras de ADR-034).
- **SMP-01 / ADR-035 (aprobada).** WAV de hasta 30 s.
  - `src/audio/wav_clip.hpp` define `maxWavSeconds`, `maxWavFileBytes` y `maxConvertedClipBytes`.
  - `SDL_ConvertAudio` necesita un buffer de `len_mult` veces el archivo (8 para 44,1 kHz en estéreo): se acota a 48 MiB en el worker y luego se copia solo el clip. Por encima de 96 kHz el máximo es de unos 16 s.
  - Se descartó `SDL_AudioStream` porque pierde el final del remuestreo en SDL2.
  - Prueba `longSamples` en `audio.tone`.
  - E2E: un WAV de 30 s a 44,1 kHz se cargó en unos 50 ms y el de 31 s se rechazó.

Pruebas: CTest 28/28 en debug, release y ASan/UBSan (macOS) y en la VM aarch64; `python3 -m unittest` 13/13 en `tools/`. Pendiente en la consola: RSS, tiempo de carga y autoguardado con clips de 30 s.

Port reconstruido con todo lo anterior: `orb -m plf-build -u root packaging/portmaster/build-port.sh`, CTest 28/28 en aarch64, comprobación de glibc superada (máximo GLIBC_2.17). `build/portmaster/pocketlofi.zip`: 3 408 884 bytes, 36 entradas con «Pocket Lo-Fi Ensayo.sh» y `ensayo/`, sha256 `839cea105c9abbaa05441659c15248fb39bf01036994ac0ebdc36e6c9ac1210a`.

## Incrementos más antiguos

CON-06 y DEMO-03 (2026-12-02).

- **Ensayo automático.** El port trae «Pocket Lo-Fi Ensayo.sh».
  - Ejecuta `tools/pocket-lofi-e2e.aarch64 ensayo/ensayo.txt` (guion SATIE v2 en modo `console`, ≈ 8 min) sobre una carpeta nueva `ensayos/FECHA-HORA/`.
  - Escribe `informe.txt` y `log.txt` (firmware, CPU, gobernador).
  - Leer el informe:
    - `INPUT mode=` dice qué vía de entrada usó.
    - Hay `STEP`/`NOTE` por acción y `PAGE`/`STATUS` por respuesta de la app.
    - Hay una línea `SEC` por segundo: carga del callback en % del plazo (casillas del 1 %), `over` (fuera de plazo), `late` (arranques a más de 1,5 periodos), frames, coste de dibujo y RSS.
    - Al final vienen `LATENCY` (40 golpes en Perform más los del jam) y `SUMMARY`.
- **Medición en audio.** Dos lecturas de `SDL_GetPerformanceCounter` por bloque y `CallbackLoad::record` (contadores atómicos, `src/audio/callback_load.hpp`). Main lee el snapshot una vez por segundo (`SessionMonitor`, `src/ui/session_report.hpp`).
- **Entrada en la consola.** `input::Diagnostics` abre un único mando, el primero con mapeo. Si ya hay uno abierto, el arnés empuja `SDL_CONTROLLERBUTTON*`/`AXISMOTION` con su identificador. `--builtin-pad-test` reproduce ese caso en escritorio.
- **SATIE.** `tools/demo/fetch_satie.sh` y `prep_satie.sh` dejan los samples en `userdata/satie/samples`. `build-port.sh` los empaqueta si existen (variable `SATIE_SAMPLES`). Sin ellos construye el port sin el ensayo y avisa.

Pruebas:
- CTest 26/26 en debug, release y ASan/UBSan (macOS) y en la VM aarch64.
- E2E `fx-master` con ASan/UBSan e informe: sin errores.
- Ensayo `console` sin ventana en macOS y con el binario aarch64 empaquetado en la VM, ambos con `--builtin-pad-test`: 1937 pasos, 91 estados y kit SATIE idéntico al de la sesión en vivo.
  - Latencia del arnés: p50 3,2 ms en macOS y 7,2 ms en la VM.
  - VM: 4 bloques aislados fuera de plazo (pico 282 %) y `late` alto. Es el driver disk escribiendo en la carpeta compartida de OrbStack; no es evidencia de la consola.

Pendiente:
- Primera ejecución en la RG35XX Pro (REL-10): instalar el zip, lanzar «Pocket Lo-Fi Ensayo» sin tocar los controles y traer `ensayos/FECHA-HORA/`.
- Riesgo: si la SDL de muOS no entrega los eventos inyectados, el informe tendrá `STEP` sin `PAGE`/`STATUS`.
- El ensayo no sustituye los 30 min de S0-08.


0.9 en escritorio (GR-01, SY-01, PF-01 y DOC-01). Versión 0.9.0.
- **Páginas.** GROOVE (SEQ F2) aplica plantillas de swing (`grooveTemplates` en `window.cpp`); SYSTEM, MIDI y POWER (SETTINGS F1/F2/F3) muestran información en vivo con `SDL_GetPowerInfo`.
- **Rendimiento.** `tests/perf_bench.cpp` (ejecutable `perf-bench`, fuera de CTest) mide el peor caso por bloque. macOS arm64 release: 128 frames p50 93,9 µs (3,5 %), p99 97,9 µs (3,7 %), máximo 123,1 µs (4,6 %). En la VM Linux aarch64 (OrbStack sobre Apple Silicon, no la consola): p99 3,6 % (128), 3,3 % (256) y 3,4 % (512); un máximo aislado de 36,9 % con 128 frames. Un Cortex-A53 rinde bastante menos: la medida que cuenta es la de la consola.
- **Port (CON-05).** `build/portmaster/pocketlofi.zip` (sha256 c3d222b9…e3c3) con la 0.9.0 y `tools/perf-bench.aarch64`.

Pruebas: CTest 25/25 en debug, release y ASan/UBSan sin advertencias, y 25/25 en la VM aarch64. Fuzz ASan/UBSan, semillas 91–93 con 1500 teclas: sin errores, NaN/Inf ni recortes. E2E `pages.txt` con capturas de GROOVE, SYSTEM (0.9.0), MIDI y POWER.
- **Documentación.** `docs/user-guide/MANUAL.md` y `docs/user-guide/ACCEPTANCE_1_0.md`: la 1.0 se acepta en la consola con esa lista.

Siguiente paso: instalar `build/portmaster/pocketlofi.zip` en la RG35XX Pro y recorrer ACCEPTANCE_1_0 (REL-10). Fuera de la 1.0: AIFF/FLAC/MP3, stretch, MIDI, USB audio, Companion, índice SQLite y `project.json`.

0.6 en escritorio (NV-01, PK-01 y RC-01; ADR-034).
- **Navegación con mando.** `workspace_controller.hpp` traduce Select+derecha/izquierda a F1/F2 fuera de Perform y Select+abajo a F3 en SETTINGS. Se detectó al documentar RECORD: con mando no se llegaba a ninguna página secundaria.
- **Paquetes.** `src/storage/package.hpp/.cpp` (`crc32`, `writeZip`, `readZip`, `exportKitPackage`, `importKitPackage`). La biblioteca suma `exportPackage`/`importPackage`, las entradas PKG (`collectPackages`) y las carpetas `imports/` y `recovery/`.
- **Recuperación.** `DesktopLibrary::autosave(slot, …)`, `collectRecovery` (AUTO) y `open` que también acepta `recovery/`. La ventana calcula la huella cada 30 s, elige la ranura inicial libre o la más antigua y espera eventos con un límite de 5 s en Perform.

Pruebas: CTest 25/25 en debug. `storage.package` cubre CRC de referencia, ida y vuelta, archivos manipulados, nombres peligrosos, kit v7 exportado e importado idéntico, numeración y paquetes inválidos sin restos. En `audio.tone` se suman la recuperación (ranuras, listado y apertura) y la captura.
- **E2E de paquetes:** `package-export`/`package-import` importan `AA-2` idéntico a `AA`, y el `unzip` del sistema lista el paquete.
- **E2E de recuperación:** `recovery`/`recovery-open` guardan `auto-1` con el patrón tras 36 s de inactividad, y la segunda ejecución lo recupera (captura de SEQ con el paso).
- **Nota de entorno:** zsh aborta un `rm` si un glob no encuentra nada; las limpiezas usan `"${S:?}/…"`.

0.5 completada en escritorio (BS-01, RS-01 y MT-02).
- **Buses.** `PadVoices::renderBlock` envía cada voz a `output` o a `busBuffers_[bus]` (256 frames) y `processBuses` filtra, satura, aplica la ganancia y suma. `render` trocea los bloques solo si `busesInUse_` o algún bus está en transición. `MixerSettings` suma `PadChannel::bus` y `buses[3]` (`padWordCount` + 1 palabras). Corrección durante las pruebas: la ganancia de un bus sin pads ahora salta en vez de deslizarse.
- **Resample.** `AudioOutput::startCapture`/`popCapture`/`stopCapture`, con `captureRing_` reservado en `open`. Página RECORD en `drawRecord`; `DesktopLibrary::saveRecording` guarda `REC-NNN.wav` y devuelve un `LibraryAction::Import`, de modo que la ventana lo aplica como cualquier importación.
- **Medidores.** `PadVoices::takePadPeaks` alimenta `MeterBlock::padPeaks` y `LevelMeter::padPeak`, y `drawMix` dibuja la línea bajo cada barra.

Pruebas: CTest 24/24 en debug, release y ASan/UBSan (`audio.tone` tiene ahora un límite de 60 s). E2E `resample.txt`: la vista BUSES muestra BUS A con 1 pad y FLT 50; `REC-001.wav` salió estéreo, de 16 bits, 2,42 s y pico 0,444, y quedó asignado a A01 (captura con la forma de onda de los cuatro golpes). Fuzz ASan/UBSan, semillas 81–83: sin errores.

FX-05 y FX-06 (cierre de 0.4 en escritorio).
- **Núcleo.** `src/core/dj_fx.hpp`: `IsolatorStage`, LR4 con dos SVF en cascada por cruce y 8 estados por canal, y `DjfxStage`, anillo de 2 s congelado al activarse, stutter con bordes de 32 frames y reverse.
- **MasterFx.** Suma `setTempo`, que el callback toma del patrón o la entrada de SONG que suena; `setMomentary`, desde `AudioOutput::setDjfxHeld`; SYNC; el isolator antes del gain con `isoMix_`; y el DJFX al principio de la cadena.
- **Ajustes y archivo.** `MasterFxSettings` suma `delaySync`, `isoLow/Mid/High` y `djfx`, empaquetados en los bits 35–59 de la segunda palabra. `fx` versión 2 con las claves `delay-sync`, `iso-low`, `iso-mid`, `iso-high` y `djfx`.
- **Interfaz.** Página FX de 20 filas, con I/X momentáneo que se suelta al cambiar de página. `src/ui/fx_presets.hpp`: presets de fábrica y de usuario.
- **Hallazgos de las pruebas.**
  - El primer isolator (bandas complementarias de 2.º orden) solo mataba 9 dB a 60 Hz y se cambió a LR4.
  - El limitador nunca volvía a 1 por precisión float; corregido a double.

Pruebas: CTest 24/24 en debug. Respuesta del isolator con KILL en graves: 60 Hz a −50 dB y 5 kHz plano. SYNC 1/4 a 120 BPM da el eco en el frame 24 000. E2E `dj.txt`: golpes cada 33 882 frames (negra a 85 BPM) que pasan a cada 8 470 (1/16) mientras se mantiene I, y el preset de usuario se guardó en `fx` versión 2. Capturas de FX y PRESETS.

ST-01 (ajustes).
- **Persistencia.** `src/ui/app_settings.hpp` (`AppSettings`, `parseSettings`/`formatSettings`, `loadSettings`/`saveSettings` en `DATA/config/settings`, `handleSettingsEvent`).
- **Ventana.** Usa `currentPalette` (puntero) para cambiar de tema en vivo y actualiza el título. `main.cpp` pasa el tema solo con `--theme`, y el arnés E2E hace lo mismo.
- **REC OFFSET.** Llama a `AudioOutput::setRecordingCompensation`; por defecto 0, hasta medir en la consola.
- **Pruebas.** CTest 23/23 en debug. E2E: el primer proceso guardó `theme midnight` y `rec-offset 10`, y el segundo arrancó en MIDNIGHT (capturas).

Plan del usuario (2026-12-01): completar 0.2 a 0.9 con pruebas en escritorio y dejar la 1.0 para la consola. Delegó la aprobación de ADR («no me pidas permiso»); se registran como «aprobada por delegación».

PR-01 (perfiles de sonido, ADR-032).
- **Núcleo.** `src/core/sound_profile.hpp` (parámetros v1, coeficientes por frecuencia, `applySoundProfile`).
- **Voces.** `PadView::profile`, `KitPad::profile` y estado por voz y preview; `mix` aplica el perfil antes del corte de graves.
- **Preview.** `AudioOutput::previewRegion(…, profile)` publica el perfil en `pendingPreviewProfile_` antes de la palabra empaquetada.
- **Chop.** `ChopParam::Profile`, entre CHOKE y SLICES. `chop.editor` cambió sus saltos de parámetro por la nueva posición.
- **Kit.** v8 con columna `C/V/D/A`; `fx` y `mixer` también se admiten en v8.
- **Corrección durante las pruebas.** VINTAGE plegaba 16–20 kHz por retener antes de filtrar; ahora filtra antes y después.

Pruebas PR-01: CTest 22/22 en debug. Respuesta medida de VINTAGE: 1 kHz 0,99, 9 kHz 0,46 y 20 kHz 0,15. E2E `profile.txt`: el golpe con VINTAGE queda a −22,5 dB de diferencia del seco, y las capturas muestran «>PRF VIN» en Chop y VINTAGE marcado en SOUND PROFILE.

MX-03 (2026-12-01) implementa [ADR-031](docs/decisions/ADR-031.md), aprobada con los campos en Y.
- **Núcleo.** `PadChannel::lowCut` (Hz de `padLowCuts`, `lowCutIndex`), 32 bits por pad y 32 palabras de seqlock.
- **Voces.** `PadVoices::Gain` suma `cutMix`, `cutG` y el estado SVF por canal; `mix` filtra antes de la ganancia solo si el corte suena o se está desvaneciendo. `trigger` limpia el filtro de un pad que estaba en silencio y `setMixer(…, sampleRate)` calcula `g = tan(π·fc/fs)`.
- **Interfaz.** `MixCursor::field` (VOL/PAN/CUT) en `mix_input.hpp`; `drawMix` con columnas VOL x = 178, PAN x = 214 y CUT x = 240, y el nombre del campo en la cabecera.
- **Kit.** `formatMixer` escribe la versión 2 solo si hay cortes; `parseMixer` lee las versiones 1 y 2.
- **Pruebas actualizadas.** `ui.mix_input` cambió sus expectativas de pan en L2/R2 por el contrato aprobado, y los escenarios `mix-channels` y `mix-save` usan J para el campo PAN.

Pruebas MX-03: CTest 21/21 en debug, release y ASan/UBSan. `mix-channels` mantiene sus niveles (L 0,0975 / R 0). `mix-save` escribe `pocket-lofi-mixer 2` con `A04 -12 -50 100 -`, y su reapertura es idéntica en 192 000 muestras. Fuzz, semillas 71–73: sin errores. Hallazgo al repetir el beat JAZZ con cortes en acordes, hats, rim y vinilo (`userdata/produccion/jazz-4-…`): la banda de 150–400 Hz baja 0,54 dB y la de menos de 120 Hz no cambia (+0,01 dB). Los graves de ese beat vienen del kick y del bajo, y el remedio es su volumen, no el corte; el diagnóstico de la prueba anterior era incorrecto.

ME-01 (2026-12-01), medidor de nivel, tras producir el beat JAZZ sin poder ver el nivel.
- **Núcleo.** `src/core/loudness.hpp`: `kWeightingFilters(rate)` (fórmulas de BS.1770), `KWeighting::sumSquares` (forma directa II transpuesta en double, protección de denormales), `MeterBlock`, `LevelMeter` (30 buckets de 100 ms, caída de 20 dB/s, retención de 2 s, LIM de 1 s) e `integratedLufs` (bloques de 400 ms al 75 %, gates −70 y −10).
- **Audio.** Tras `masterFx_.process` el callback mide el bloque y hace `meterBlocks_.push` (SPSC de 256; `droppedMeterBlocks_` cuenta lo perdido). `MasterFx::takeLowestEnvelope` informa al medidor del limitador.
- **Interfaz.** La ventana vacía la cola en cada vuelta de Perform, redibuja solo si cambian los valores mostrados y sondea a 16 ms mientras MIX o FX están visibles. `drawMeter` está en la cabecera de MIX (x = 124) y al pie de FX (y = 183). F12 guarda `DATA/screenshots/screen-NNN.bmp` tras dibujar.
- **Exportación.** `renderBeat` mide lo que escribe y `BeatExportResult::integratedLufs` llega al mensaje de estado.

Pruebas ME-01: CTest 21/21 en debug, release y ASan/UBSan. `core.loudness` reproduce los coeficientes de la norma y la referencia de −3,01 LUFS (también a 44,1 kHz). En el gating la medición da −20,13 en lugar de −20 porque los bloques que cruzan el borde cuentan, como pide la norma; la tolerancia es de 0,2 LU. El medidor en C++ coincide con un analizador Python independiente (coeficientes de la tabla) en los tres WAV de la prueba de producción: −15,3, −17,6 y −13,6 LUFS. E2E `meter.txt` con capturas: barras y «S −24.8» en MIX, LIM encendido con GAIN +12 en FX y «EXPORTED AA.WAV 2.8S −12.0 LUFS» en Projects (copias en `userdata/capturas/`). Fuzz ASan/UBSan, semillas 61–63: sin errores. El port de la consola no incluye ME-01.

CON-04 (2026-12-01): port reconstruido en `plf-build` con todo lo de la sesión (FX, mixer, kits v6/v7 y exportación). `build-port.sh` sin avisos con GCC 10.2.1, CTest 20/20 en aarch64, comprobación de glibc superada (máximo GLIBC_2.17; dependencias `libSDL2-2.0.so.0`, libpthread, libm y libc). `build/portmaster/pocketlofi.zip`: 762 377 bytes, 20 entradas con `userdata/exports/`, sha256 `70d19a1cc8328cc6bd75dea9b7a94460b9d3ec4d978f537b393f6e37a3b22128`. La lista de `packaging/portmaster/README.md` suma los puntos 7 (MIX) y 8 (exportación). Sigue pendiente la primera prueba física en la RG35XX Pro, con su `log.txt`.

EX-01 (2026-12-01), exportación del beat. Decisiones del usuario: SONG si tiene entradas o el patrón de SEQ; una vuelta más la cola; PCM 16 bits 48 kHz con dither; F3 en Projects sin sobrescribir.
- **Render.** `src/audio/beat_export.hpp/.cpp`: `renderBeat` (voces, `SequencerClock` y `MasterFx` propios; `fx.reset()` tras `apply` para empezar sin fundido) envía bloques a un `BeatSink`. La vuelta termina en `clock.frameOf(lengthTicks)` de la última entrada; la cola usa `voices.render` sin reloj y el umbral `exportQuietLevel`. `Pcm16Encoder` aplica TPDF con `exportDitherSeed` y deja los ceros exactos. `exportBeatWav` valida el nombre como los kits, escribe un temporal oculto, parchea la cabecera y renombra al primer nombre libre.
- **Biblioteca.** `DataFolders::exports` y `DesktopLibrary::exportBeat`, que corre en el mismo hilo de trabajo que guardar y abrir; `LibraryAction::Export` solo cambia el estado de la pantalla.
- **Interfaz.** Projects: F3 o el botón «F3 EXPORT» (R1 en el mando, en `workspace_controller.hpp`) toman una instantánea de kit, patrones, SONG, patrón editado, FX, canales y frecuencia de la sesión. El nombre puesto con F1 se muestra truncado a 10 caracteres en x = 256.
- **Límite conocido.** Se exporta a la frecuencia negociada por el dispositivo, porque los clips ya están convertidos a ella; en desktop es 48 kHz.

Pruebas EX-01: CTest 20/20 en debug, release y ASan/UBSan. La prueba de exportación cubre la vuelta exacta (96 000 frames a 120 BPM y 288 000 en una SONG 120 + 60 BPM), golpes en su frame, cola de delay que termina sola, cola de crackle limitada a 480 000 frames con final en cero, mute, siete rechazos de petición, sink que falla, cabecera, dither determinista (|error| ≤ 1,5 LSB), `NOMBRE-2.wav`, ausencia de temporales y relectura con `WavClip::loadPcm16`. E2E `export-wav.txt`: `exports/AA.wav` estéreo de 16 bits a 48 kHz, 189 370 frames (un compás de 135 529 a 85 BPM más 1,12 s de cola), kick en el frame 0, keys en 67 764 y ecos a +12 000. Fuzz ASan/UBSan, semillas 51–53 (con F3 en el teclado aleatorio): sin errores. El port de la consola no incluye MX-01, MX-02 ni EX-01.

MX-02 (2026-12-01) implementa [ADR-030](docs/decisions/ADR-030.md), aprobada por el usuario: kit v7 con rechazo explícito en builds anteriores, y se guardan también los canales de pads vacíos.
- **Almacenamiento.** En `perform_kit.cpp`: `formatMixer` (solo canales no neutros, en orden de pad), `parseMixer` (cabecera exacta, cuatro campos por línea con un espacio, pads ascendentes sin repetir, volumen −48…6, pan −50…50, enteros sin ceros a la izquierda ni `+` ni `-0`, estado `-`/`M`/`S`/`MS`, sin líneas neutras, archivo no vacío, 2048 bytes) y `loadKitMixer` (`mixer` ⇔ `format` 7). `loadKitFx` acepta `fx` en v6 o v7, y v6 sigue exigiendo `fx`. `savePerformAssets` recibe `MixerSettings`; con canales escribe `mixer` y usa la versión 7, que lleva también `fx` si hay FX.
- **Interfaz y terminal.** `LibraryResult::mixer` y `DesktopLibrary::save(…, mixer)` llevan los canales; la ventana los aplica al abrir y al arrancar con `--kit` (`startupMixer`), y `main.cpp` los conserva en `--save-kit`.

Pruebas MX-02: CTest 19/19 en debug, release y ASan/UBSan (`audio.tone` incluye `kitMixerRoundTripAndRejection`). E2E en dos procesos: `mix-save.txt` (A01 en mute, A04 a −12 dB y L50, guardar `AA`) escribió v7 con `A01 0 0 M` y `A04 -12 -50 -` y produjo L 0,0975 / R 0 con el kick callado. `mix-reopen.txt` (Projects) y un arranque con `--kit AA` fueron idénticos muestra a muestra durante 96 000 frames. `--save-kit` copió `mixer` byte a byte en v7, y un `mixer` con una línea neutra hizo fallar `--kit` con «Invalid kit mixer». El zip de PortMaster no incluye MX-01 ni MX-02.

MX-01 (2026-12-01), inicio de 0.5. El usuario aprobó tres decisiones: mute gana sobre solo, centro del pan sin cambio de nivel, y guardado en el kit en una ADR posterior.
- **Núcleo.** `src/core/mixer.hpp`: `PadChannel`, `MixerSettings` (16 bits por pad, 16 palabras), `audible()` y `channelGains()`, con ganancia exacta 1 en 0 dB y centro y 0 exacto en el lado opuesto de un paneo extremo. `src/core/seqlock.hpp`: `SeqlockWords<N>`, un escritor sin espera; el lector descarta una lectura rota y reintenta en el bloque siguiente. `src/core/linear_ramp.hpp` contiene `LinearRamp`, extraída de dusty_fx.
- **Audio.** `PadVoices::setMixer` fija los objetivos (rampa si el pad suena, salto si no) y `trigger` arranca un pad silencioso en su objetivo. En `mix` la muestra se multiplica por `gain * channelGain`, de modo que una ganancia de 1 es bit-exacta. `AudioOutput::setMixer` publica por seqlock y el callback aplica con rampa de `freq/100` frames. Los FX usan ahora `SeqlockWords<2>`. Tras el reinicio de voces del tono o WAV de diagnóstico se reaplica `mixer_`; `open` restablece `appliedMixer_`.
- **Interfaz.** `src/ui/mix_input.hpp` y `drawMix`. Controles: cruceta arriba/abajo para elegir pad, izquierda/derecha ±1 dB, 2/4 (L2/R2) pan ±5, L (A) mute, I (X) solo, 1/3 (L1/R1) banco; B vuelve y Y queda reservado para buses. Abrir un kit en Projects restablece los canales.

Pruebas MX-01: CTest 19/19 en debug, release y ASan/UBSan. `mixer-test` también limpio con ThreadSanitizer (compilado aparte: 8 430 lecturas consistentes, ninguna mezclada). E2E `mix-channels.txt` (kick en A01, keys en A04): seco pico L/R 0,2745; con −12 dB y L50, L 0,0975 (= 0,2745 × 0,3552) y R 0,0000; en mute, sin sonido; con solo en A01 suena solo el kick. Fuzz ASan/UBSan, semillas 41–43: sin errores ni NaN. El port de la consola no incluye MX-01 (se reconstruyó antes).

CON-03 (2026-12-01): port reconstruido en esta Mac. OrbStack no se pudo instalar con `brew install --cask orbstack` (macOS terminó `orbctl brew-postflight` con KILL, también fuera del sandbox); el usuario lo instaló a mano y se creó `plf-build` (Debian 11 arm64, glibc 2.31). `packaging/portmaster/setup-build-machine.sh` instaló dependencias de archive.debian.org (GCC 10.2.1, CMake 3.25.1 de backports) y SDL2 2.32.10 en `/opt/sdl2` con el sha256 verificado. El primer build pedía GLIBC_2.27 (`powf`) y GLIBC_2.29 (`pow`, `exp`), introducidos por los FX; `src/core/glibc_compat.hpp` (incluido por `dusty_fx.hpp`, activo solo en Linux aarch64 con glibc) los fija a GLIBC_2.17 y `build-port.sh` ahora falla si el máximo supera 2.17. Resultado: compilación sin avisos con GCC 10, CTest 17/17 en aarch64, binario que solo necesita `libSDL2-2.0.so.0`, libpthread, libm y libc con GLIBC_2.17, y `build/portmaster/pocketlofi.zip` (sha256 `517ede4245a5f33e715901c0bb454ece9ce084d10ec040dfa16ee1b5feaf7c16`, 19 archivos). `master-fx-test --bench` en la VM: 0,34 % de tiempo real (Apple Silicon virtualizado, no es la consola). Pendiente: probar el zip en la RG35XX Pro (lista en `packaging/portmaster/README.md`, punto 6 para FX) y medir allí la CPU de los FX.

FX-04 (2026-12-01) implementa [ADR-029](docs/decisions/ADR-029.md), aprobada por el usuario con dos decisiones: kit v6 (los builds anteriores rechazan el kit en vez de reproducirlo sin efectos) y FX apagados al abrir un kit sin `fx`. En `perform_kit.cpp`: `fxKeys` (orden de cadena), `formatFx`, `parseFx` (cabecera exacta, quince claves en orden, enteros sin ceros a la izquierda, signo solo en `gain`, `\n` final, 512 bytes) y `loadKitFx`, que exige `fx` ⇔ `format` v6. `savePerformAssets` recibe `MasterFxSettings` y, si difieren de los valores por defecto, escribe `fx` y fuerza `writeRegionKit(…, 6)`; `loadRegionKit` acepta v6 con las siete columnas de v5. `LibraryResult::fx` y `DesktopLibrary::save(…, fx)` llevan los ajustes; la ventana los aplica al abrir (`masterFx = result->fx`) y al arrancar con `--kit` (`startupFx`); `main.cpp` los conserva en `--kit … --save-kit`. Consecuencia: el port de CON-01 no abre kits guardados con FX hasta reconstruirlo.

Pruebas FX-04: CTest 17/17 en debug, release y ASan/UBSan (`audio.tone` incluye `kitFxRoundTripAndRejection`). E2E en dos procesos: `fx-save.txt` (DELAY 40, VINYL 60, GAIN −3, A04, guardar `AA`) escribió `format` v6 y el `fx` esperado; `fx-reopen.txt` (abrir `AA` en Projects) y un arranque con `--kit AA` reprodujeron el golpe idéntico muestra a muestra durante 96 000 frames. `--kit AA --save-kit BB` copió `fx` byte a byte en v6, y un `fx` corrupto hizo fallar `--kit` con «Invalid kit FX». Nota: el primer intento de E2E usó un binario release anterior a los cambios; se recompiló y se repitió.

FX-03 (2026-12-01), delay y reverb. `src/core/space_fx.hpp`: `DelayStage` (un segundo por canal reservado en `prepare`, lectura Hermite, feedback por pasa-altos 100 Hz y pasa-bajos 4,5 kHz y `softClip`, así la muestra escrita queda en ±1; TIME se desliza con constante de 50 ms y como mucho 0,5 frame por frame) y `ReverbStage` (difusores allpass 142/379 y líneas 1031/1327/1523/1801 a 48 kHz escaladas a la frecuencia real, matriz Hadamard/2, amortiguación de un polo a 5 kHz, ganancia por línea según T60, salida L = líneas 0+2 y R = 1+3). Ambas devuelven solo la señal húmeda; `MasterFx::processSpace` la suma a la seca antes de Vinyl. El fundido on/off escala lo que entra y lo que vuelve, y al terminar de apagarse la etapa se limpia (las colas se cortan en 10 ms). `flushDenormal` en los lazos. `MasterFxSettings` suma delay, delayTime (×10 ms, por defecto 25), feedback (0–90, por defecto 35), reverb y reverbSize (por defecto 50); `pack` devuelve `Words{first, second}`. `AudioOutput::setMasterFx` publica las dos palabras con un seqlock (`masterFxSequence_` impar mientras escribe); el callback descarta una lectura rota y reintenta en el bloque siguiente. Página FX de quince filas: DELAY, TIME, FDBK, VERB, SIZE, VINYL, CRACKLE, TAPE, HISS, WOW, BITS, RATE, CUTOFF, RESO, GAIN.

Pruebas FX-03: CTest 17/17 en debug, release y ASan/UBSan. `master-fx-test --bench` (release, macOS arm64): 0,029 s por 10 s de audio con todo activo (0,29 % de tiempo real). E2E `fx-space.txt` (kick en A01): ecos cada 300 ms con picos 0,232 → 0,060 → 0,013 → 0,004; con VERB 60 la cola dura ~1,2 s frente a ~0,35 s en seco, con L ≠ R. `fx-master` y `fx-dusty` repiten sus valores. Fuzz ASan/UBSan, semillas 31–33 × 400 teclas: sin errores ni NaN. Pendiente: escucha manual, CPU en la consola, sincronía del delay con el BPM y persistencia en el kit (ADR).

FX-02 (2026-12-01), Vinyl y Cassette. `src/core/dusty_fx.hpp` agrupa las piezas: `LinearRamp` (movida desde master_fx), `NoiseSource` (xorshift32, semilla), `OnePole` TPT, `softClip` racional, `hermite4`, `StageControl` (fundido on/off de 10 ms, cantidad suavizada y refresco de coeficientes cada 16 frames contados entre bloques; una etapa inactiva no calcula nada) y las etapas `VinylStage`, `TapeStage`, `WowStage`, `CrackleStage` y `HissStage`. `MasterFx` las ejecuta antes del crusher. `MasterFxSettings` suma vinyl, crackle, tape, hiss y wow (0–100, 0 = off) y se empaqueta en 64 bits con todos los campos desplazados a cero, sin bit de presencia: `pendingMasterFx_` y `appliedMasterFx_` empiezan en el empaquetado por defecto. `prepare` reserva la línea de retardo (ya no es noexcept); `AudioOutput::prepareMasterFx` la envuelve en try/catch y se llama antes de arrancar el dispositivo. `latencyFrames()` devuelve 81 frames a 48 kHz solo con WOW activo. Decisión: Vinyl y Cassette comparten una sola etapa de wow/flutter (DSP.md pedía modulación en ambos). La página FX tiene diez filas (VINYL, CRACKLE, TAPE, HISS, WOW, BITS, RATE, CUTOFF, RESO, GAIN) y muestra seis con desplazamiento.

Pruebas FX-02: CTest 17/17 en debug, release y ASan/UBSan. `master-fx-test --bench` (release): 0,021 s por 10 s de audio con todo activo (0,21 % de tiempo real) en macOS arm64; falta medir en la RG35XX Pro. E2E `fx-dusty.txt` con `keys.wav`: seco pico 0,2745/RMS 0,051; con VINYL 60, TAPE 100 y WOW 100 pico 0,2345/RMS 0,057 (menor factor de cresta) y forma de onda desplazada; CRACKLE sobre silencio RMS 0,0095, pops hasta 0,139, canales independientes. `fx-master.txt` repite los valores de FX-01. Fuzz ASan/UBSan, semillas 21–23 × 400 teclas: sin errores, sin NaN, pico ≤ 0,443. Pendiente la escucha manual.

FX-01 (2026-12-01), inicio de 0.4 Dusty Circuits. `src/core/master_fx.hpp` (núcleo sin SDL) define `MasterFxSettings` (enteros acotados, `pack`/`unpack`; desde FX-02 en 64 bits) y `MasterFx` con `prepare`, `reset`, `setParameter`, `apply`, `process(L, R, n, stride)` y `latencyFrames = 0`. Orden: bitcrusher → filtro → gain → limitador → clamp. `AudioOutput::setMasterFx` publica los ajustes en `pendingMasterFx_`; el callback los aplica al inicio del bloque y procesa toda la salida (Perform, SEQ, SONG, tono y WAV de diagnóstico). `open` prepara la cadena antes de arrancar el dispositivo. La página FX (`src/ui/fx_input.hpp`, `drawFx` en `window.cpp`) edita la copia de main: cruceta arriba/abajo fila, izquierda/derecha ±1, 2/4 (L2/R2) ±10, J (Y) apaga la fila; B y Esc vuelven. Decisión: INPUT_UI propone para FX «A enable, B disable, Y presets»; FX-01 usa Y para apagar y deja B como volver, sin cambiar el mapeo del mando ni la prueba de `chop.editor`. Pendiente confirmarlo cuando existan presets.

Pruebas FX-01: CTest 17/17 en desktop-debug, desktop-release y desktop-sanitizers (macOS arm64). E2E `fx-master.txt` con `keys.wav` en A04: seco pico 0,2745 y 13 480 valores distintos; con 6 bits el 100 % de las muestras cae en la rejilla de 1/32 (17 niveles); con +10 dB pico 0,868 (= 0,2745 × 3,162). Fuzz de teclado con ASan/UBSan, semillas 11–13 × 400 teclas: sin errores, sin NaN y pico ≤ 1,000. Pendiente: escucha manual, CPU en la consola, persistencia de FX en el kit (requiere ADR por cambio de formato), resto de efectos y mixer.

Corrección de build (2026-11-30) sobre `670f7f5`. El commit dejó `output->callbackFrame_` en el callback del tono de diagnóstico, donde `output` no existe, y el proyecto no compilaba. Se eliminó la línea; el contador de frames pertenece solo al callback de Perform. Se actualizaron `check_invalid_argument.cmake` (uso con `--latency-probe`) y `seqEditing()` en `perform_pad_input.cpp` (ciclo de X con COPY y CLEAR de DESK-32). En macOS arm64, `desktop-debug`, `desktop-release` y `desktop-sanitizers` compilan sin advertencias y CTest pasa 12/12 en cada preset, sin errores ASan/UBSan. El analizador Python pasa 4/4. Con esto, DESK-32 a DESK-35 quedan con build y CTest verificados; siguen pendientes la escucha manual, las mediciones de latencia, la aprobación de ADR-028 y la consola.

DESK-36 (2026-11-30) implementa [ADR-028](docs/decisions/ADR-028.md), aprobada por el usuario. `storage::parseSong`, `formatSong` y `loadKitSong` en `perform_kit.cpp` leen y escriben el archivo `song`. `savePerformAssets` recibe la cadena; Projects (`DesktopLibrary`), la ventana (`--kit`) y `--save-kit` la conservan. Abrir un kit sustituye `song.chain` por la del kit. Pruebas en `audio_tone.cpp`: ida y vuelta con orden, repetición y ranura vacía; 16 entradas; cadena vacía sin archivo; kits antiguos; rechazo de versión, tamaño, symlink y cadena inválida antes de crear el destino; parser estricto; reapertura en Projects; render de la cadena reabierta con las fronteras de ADR-026. Dos mutaciones del código (aceptar `PTN00` y no escribir `song`) hacen fallar el test. Tres presets 12/12 sin advertencias. CLI comprobada: `--kit a --save-kit b` copia la cadena y un `song` con `PTN17` impide crear el destino.

Prueba manual pendiente: en SONG crea PTN01, PTN02, PTN01 con golpes en dos patrones, guarda desde Projects con F1/F2, reinicia la app, abre el kit y pulsa Start en SONG. Debe sonar la misma cadena. Abre después un kit sin cadena y comprueba que SONG queda vacío.

QA-01 y DESK-37 (2026-11-30). El usuario pidió que las pruebas las haga el agente y que solo pruebe en la consola una versión estable. `pocket-lofi-e2e` (ver `tests/e2e/README.md`) ejecuta la ventana real sin pantalla con teclas inyectadas y audio a disco. Lanzar la app desde el shell en segundo plano la cierra al instante; usar el arnés o el panel de Terminal. Escenarios verificados: SONG guardado y reabierto, SEQ completo, REC y cambio de PTN en vivo; fuzz de 3 × 1 200 teclas con ASan/UBSan limpio. Se corrigió DESK-37 (tres ranuras de patrón, reclamo del cambio en el callback y cancelación); una revisión independiente del protocolo no encontró carreras ni errores de orden de memoria, y señaló dos fallos que se corrigieron: elegir de nuevo el patrón ya en cola (o recién entrado en la barra) encolaba un duplicado que lo reiniciaba, y el test de cancelación podía fallar si perdía la carrera con la barra. Siguiente: S0-01 y S0-07, que necesitan saber el firmware de la RG35XX Pro y autorización para instalar un toolchain Linux ARM64.

CON-01 (2026-11-30). Hay un port de PortMaster listo en `build/portmaster/pocketlofi.zip` (ver `packaging/portmaster/README.md`); el usuario lo probará en la RG35XX Pro con muOS. Entorno: OrbStack (instalado con autorización) y la máquina `plf-build` (Debian 11 arm64, SDL2 en `/opt/sdl2`). Se reconstruye con `orb -m plf-build -u root packaging/portmaster/build-port.sh`. Al recibir `ports/pocketlofi/log.txt` de la consola, registrar en S0-01 glibc, SDL, audio negociado y resolución. Riesgos abiertos: Perform pide bloques de 128 frames por defecto (en H700 puede haber crujidos; SYSTEM propone 512); CON-02 permite cambiarlo con `AUDIO_FRAMES` en el lanzador, mapeo físico de botones sin validar y ausencia de gptokeyb (sin hotkey de salida forzada).

KIT-02 y DEMO-01 (2026-11-30). Design Kit v7 analizado en `docs/research/DESIGN_KIT_V7.md` (el zip sigue fuera del repo). Demos de beat por mando en `docs/user-guide/BEAT_DEMOS.md`; herramientas en `tools/demo`. Los samples y kits de las demos viven en `userdata/` (ignorado). El usuario aprobó la demo DUSTY y autorizó commit y push. LEGAL-01 (registros por WAV) quedó pospuesto por decisión del usuario.

## Pruebas y pendientes

Debug, release y ASan/UBSan pasaron seis pruebas cada uno en macOS antes de los incrementos de audio. Pasó el smoke test del modo RG35XX Pro también con el backend nativo. En otra ejecución nativa SDL detectó un Nintendo Switch Pro Controller, sin confirmar identidad ni pulsaciones físicas. Se verificaron teclado simulado y joystick virtual SDL en macOS arm64, incluidos ejes, zona muerta, posiciones, Start/Select, cuatro hombros, pulsaciones simultáneas, duración y desconexión. Ningún GUID ni índice físico del 80NB se fijó a partir de la simulación. S0-04 queda para validar los controles integrados de RG35XX Pro; el 80BitDo se descartó. S0-05 y S0-06 ya avanzaron en Windows desktop.

En una prueba física en macOS, SDL anunció repetidamente el mismo mando sin registrar pulsaciones del joystick. El diagnóstico permite ahora eventos del mando sin foco y registra desconexiones. La prueba sin el driver HIDAPI de Switch no enumeró el mando. Pendiente repetir con conexión Bluetooth estable o USB y confirmar eventos físicos.

Se añadió persistencia local de la posición de la ventana y una indicación en pantalla para probar teclado o mando. Debug, release y ASan/UBSan pasaron las seis pruebas. Sigue pendiente verificar eventos físicos con el mando conectado.

En macOS por USB, IOKit reconoce el 80NB como 8BitDo Ultimate C. SDL enumeró el dispositivo como joystick crudo y recibió un evento de hat con `SDL_JOYSTICK_HIDAPI=0 SDL_JOYSTICK_MFI=0`. En la prueba con los drivers predeterminados SDL enumeró cero dispositivos. El mapeo físico sigue pendiente.

Una captura USB con IOHID acotada al 8BitDo y sondeo explícito de SDL encontró el dispositivo (6 ejes, 15 botones y 1 hat), pero no registró cambios de botones ni ejes durante la captura. El valor inicial del hat no confirma una pulsación. El teclado se confirmó por prueba directa del usuario. Queda pendiente comparar con una sesión Bluetooth sin cable.

Investigación USB del 80NB: el dispositivo físico enumeró como `2dc8:3018`. Forzar temporalmente `SDL_GAMECONTROLLERTYPE=0x2dc8/0x3018=SwitchPro` hizo visible un joystick en el conteo de SDL 2.32.10, pero desapareció antes de que SDL pudiera abrirlo. El modo IOKit lo enumera sin eventos físicos verificados. Pendiente probar por Bluetooth con el driver normal y el cable desconectado. [Manual del 80NB](https://download.8bitdo.com/Manual/Controller/Ultimate/Ultimate-C-Bluetooth-Controller.pdf) · [Driver SDL2](https://github.com/libsdl-org/SDL/blob/release-2.32.10/src/joystick/hidapi/SDL_hidapi_switch.c)

Prueba física por Bluetooth: macOS registró 8BitDo UM C NS (2dc8:3018). SDL lo abrió como joystick crudo por IOKit (6 ejes, 16 botones, 1 hat). El usuario confirmó varios intentos de pulsación. No se observaron transiciones de botones ni ejes en el registro de Pocket Lo-Fi ni en la captura IOHID/SDL. El backend predeterminado enumeró cero joysticks y el driver Switch Pro forzado perdió el dispositivo antes de abrirlo.

Prueba nativa de macOS sin SDL: IOHID abrió un dispositivo Bluetooth para el VID/PID del 80NB. GameController no enumeró ningún mando y, durante una captura de 45 segundos, IOHID recibió cero informes y GameController cero callbacks. No se modificó el firmware. Queda pendiente comprobar el mando en una plataforma oficialmente compatible o repetir con un emparejamiento Bluetooth nuevo.

USB directo sin Bluetooth: HIDAPI abrió una sola interfaz del 80NB (2dc8:3018, uso 1/5). La escritura de 64 bytes del comando de estado Switch `80 01` devolvió 64, sin respuesta del mando. La sonda detuvo la inicialización y leyó durante 35 segundos, con cero informes. El descriptor USB del dispositivo declara 0x01/0x02 como entradas y 0x01/0x81 como salidas. El protocolo de activación de este modelo sigue sin verificar. No se modificó el firmware.

Primera inspección en Windows: el Control Center existente mostró `8BitDo Ultimate C 2dc8:3018` como dispositivo en modo no compatible; no mostró un mando conectado porque su driver exige VID/PID Switch `057e:2009`. `pnputil /enum-devices /connected` encontró `HID\VID_2DC8&PID_3018\6&263fe3ae&0&0000` como dispositivo de juego compatible con HID, estado Iniciado, driver `input.inf` y extensión `hidgamepad.inf`, además de la interfaz USB. La sonda `node scripts/probe-hid.js` terminó con código 1 al no encontrar modo Switch (`057e:2009`); `node-hid` también devolvió lista vacía para esos VID/PID. PnP confirma que Windows enumera el dispositivo, pero no prueba eventos de botones. Falta repetir con USB y Bluetooth desconectado confirmados, comprobar pulsaciones fuera de Pocket Lo-Fi y esclarecer la discrepancia con `node-hid`.

Build Windows autorizado y verificado: CMake/CTest 4.4.4, Visual Studio Build Tools 2026 18.12.1, MSVC 19.52.37029.0, Windows SDK 10.0.26100.0 y SDL2 2.32.10 VC x64. Build de Pocket Lo-Fi y pruebas: `cmake --build build/windows --config Debug --parallel 1` y `ctest --test-dir build/windows -C Debug --output-on-failure`; seis de seis pruebas pasaron. Para ejecutar, se añadió el directorio `lib/x64` de SDL2 al PATH del proceso. El preset `desktop-*` sigue siendo Unix Makefiles; conservar el generador Visual Studio en `build/windows`.

CMake configuró con `-G "Visual Studio 18 2026" -A x64` y `SDL2_DIR` en `build/dependencies/SDL2-VC/SDL2-2.32.10/cmake`. Un primer build con paralelismo sin límite no mostró progreso visible y se interrumpió; el build serial pasó limpio tras hacer explícita la conversión de longitud del GUID a `int`.

Pocket Lo-Fi `--anbernic-dev` abrió el mando como `CONNECTED / RAW ONLY`; SDL informa `Dispositivo de juego compatible con HID`, GUID `03009C25C82D00001830000000007700`, sin mapeo GameController. En la sesión USB actual, tras varias pulsaciones y movimientos reportados por el usuario, no aparecieron líneas `BUTTON` en stdout ni cambios del campo `rawEvent`/ejes en ventana; PnP seguía indicando el dispositivo Iniciado. El usuario reporta que el detector existente sí había funcionado antes por USB en esta PC. El Control Center actual detecta `2dc8:3018` como otro modo, pero su implementación solo conecta `057e:2009`; la diferencia con la prueba anterior no está resuelta. No se comprobó entrada fuera de las apps. Mantener USB y no fijar mapping hasta reproducir y verificar posiciones.

El contenido completo de `Pocket-LoFi-Design-Kit-v1.zip` quedó extraído en `Pocket-LoFi-Design-Kit-v1/` (593 archivos). Después de cerrar S0-04, revisar e integrar su información útil al proyecto por partes, comparándola con los contratos actuales. No sobrescribir la documentación vigente con `legacy/` ni tratar mockups o fixtures como implementación verificada.

## Retomar en Windows

Clonar `https://github.com/vargased94/pocket-lofi.git` y trabajar desde `main`. Los presets `desktop-*` usan Unix Makefiles. Para un primer build en Windows con Visual Studio y CMake, usar un directorio de build nuevo y pasar `SDL2_DIR` si CMake no encuentra el paquete SDL2 2.32.10. El paquete debe corresponder a la arquitectura seleccionada.

```powershell
cmake -S . -B build/windows
cmake --build build/windows --config Debug
ctest --test-dir build/windows -C Debug --output-on-failure
.\build\windows\Debug\pocket-lofi.exe --anbernic-dev
```

Si se enlaza SDL2 dinámicamente, asegurar que la DLL esté junto al ejecutable o en PATH. Compilación Debug de Windows y CTest 7/7 verificados. S0-04 queda en espera de los controles integrados de RG35XX Pro; el usuario descartó el 80BitDo y no se debe reabrir su diagnóstico.

### Resultado USB más reciente (2026-11-29)

Steam quedó completamente cerrado. El mando permaneció por USB, sin Bluetooth, en modo Switch Pro (057e:2009, HID iniciado). El Control Center registró 0/18 botones en reposo, una pulsación de +, −, L, R, ZL, ZR cada uno y los cuatro extremos de ambos sticks; ambos regresaron al centro. El panel joy.cpl no abrió una ventana. Pocket Lo-Fi SDL predeterminado mostró CONNECTED / RAW ONLY, GUID 03009C257E0500000920000000007700, varios botones raw en estado sostenido y transiciones repetidas aunque los ejes estaban centrados. Desactivar SDL_JOYSTICK_WGI solo para el proceso dejó Pocket Lo-Fi sin dispositivo, incluso con HIDAPI Switch habilitado y RawInput sin desactivar. Eso apunta a WGI como la ruta usada por la configuración predeterminada, pero no identifica la fuente de los estados espurios. No cambiar firmware ni fijar mapping.

La pulsación aislada de + en Pocket Lo-Fi SDL predeterminado produjo el mismo resultado aparente que el reposo, según el usuario; no separó la entrada del ruido. No volver a pedir esa misma prueba. El usuario descartó el 80BitDo; no continuar ese diagnóstico. Build/CTest no se repitieron porque no hubo cambios de código.

Prueba de teclado físico en Pocket Lo-Fi Windows (2026-11-29): el usuario reportó haber completado las teclas y ejes disponibles; el registro SDL contiene transiciones de NORTH, WEST, SOUTH, EAST, L1, L2, R1, R2, cruceta, SELECT, START y MENU. La ventana mostró valores de eje durante la prueba. L3 y R3 quedaron pendientes: el diagnóstico no les asigna teclas. Esta prueba confirma el camino de teclado y no resuelve el ruido del 80NB en SDL.

### Enfoque acordado (2026-11-29)

No probar ni investigar el 80BitDo. El teclado físico está confirmado para el trabajo desktop; el usuario completó las teclas y ejes disponibles, salvo L3/R3, que no tienen asignación de teclado. Mantener S0-04 en espera de validación física con los controles de la consola RG35XX Pro. El trabajo de audio desktop no depende del mando.
### S0-05 — salida SDL2 (2026-11-29)

Implementado en Windows desktop. P reproduce un tono estéreo de 440 Hz, −24 dBFS, 1 segundo, fade in/out de 10 ms. El estado visible reporta formato SDL negociado; en esta máquina fue 48000 Hz, F32, 2 canales, 512 frames. El usuario confirmó que el tono se oye. El callback usa una petición atómica lock-free (varias pulsaciones pendientes se coalescen), no asigna ni destruye memoria y procesa float estéreo; el cierre pausa y cierra el dispositivo antes de destruir el generador.

Pruebas: cmake --build build/windows --config Debug --parallel 1 y CTest Debug 7/7 aprobados. Para CTest, añadir build/dependencies/SDL2-VC/SDL2-2.32.10/lib/x64 al PATH del proceso; sin esa DLL las pruebas de ejecutables fallan al arrancar. La prueba audio.tone usa SDL_AUDIODRIVER=dummy. La salida física de la RG35XX Pro sigue pendiente.

### S0-06 — clip WAV (2026-11-29)

Implementado y verificado en Windows desktop. V reproduce un WAV PCM16 sintético de 330 Hz, aproximadamente −24 dBFS y 250 ms. Se valida el tamaño RIFF y los límites de chunks antes de SDL; se carga y convierte a float32 estéreo antes del callback. El clip permanece inmutable mientras vive el dispositivo. El usuario confirmó que lo escucha; la ventana muestra `V:WAV READY`. CTest Debug pasa 7/7: WAV válido, truncado, IEEE float no admitido, salida finita/estéreo, silencio final y cero operaciones de heap durante render. La salida física en RG35XX Pro queda pendiente.

S0-07 (firmware, ABI, libc y SDL2 de RG35XX Pro) sigue pendiente de consola. En desktop, continuar con DESK-02: cargar un WAV local en un pad, validarlo y prepararlo fuera del callback.

### DESK-01 — primera pantalla Perform (2026-11-30)

Se añadió `--perform-dev`: pantalla pixel art con pads A01–A04; J/I/K/L los disparan como Y/X/B/A, sin interferir con el diagnóstico. Los pads comparten el clip sintético y una sola voz, y la UI lo indica. CTest de mapping y smoke UI incluido. Próximo incremento desktop: cargar un WAV local en un pad fuera del callback; no prometer todavía bancos, voces independientes ni guardado.

### DESK-02 y consola (2026-11-30)

En la Mac mini, `./build/desktop-release/pocket-lofi --perform-dev --wav build/perform-a01.wav` carga el WAV de prueba local en A01. A02–A04 conservan el clip sintético; los cuatro usan una voz. Los presets de este workspace tienen configurado el SDL2 exacto en la caché de CMake. Pasaron 9/9 pruebas en cada preset y el smoke con y sin archivo válido. El usuario confirmó reproducción audible al pulsar las teclas de Perform en la Mac mini el 30 de noviembre.

Las capturas de la consola confirman MustardOS 2606.0 Andromeda, build `db2a3bd0`, Linux 4.9.170, `aarch64` y pantalla 640 × 480. Para S0-01 y S0-07 falta extraer o inspeccionar el userspace de esa versión. Si hay terminal o SSH en la consola, recoger primero esta información de solo lectura:

```sh
uname -m
command -v getconf >/dev/null && getconf LONG_BIT
command -v getconf >/dev/null && getconf GNU_LIBC_VERSION
ls -l /lib/ld* /lib64/ld* /lib/libc.so* /usr/lib/libSDL2* /lib/libSDL2* 2>/dev/null
ls /dev/dri /dev/input /dev/snd 2>/dev/null
```

Registrar después la clase, máquina e intérprete ELF de un ejecutable del firmware y los símbolos requeridos por el build ARM. El frontend oficial usa una cadena `aarch64-buildroot-linux-gnu` para Cortex-A53. Falta conseguir un sysroot compatible y verificar SDL2 contra él. El ejecutable generado en la Mac es Mach-O; aún no hay paquete para consola. [Frontend de MustardOS](https://github.com/MustardOS/frontend/blob/main/README.md).

### Prioridad de trabajo

Desarrollo y verificación de la beta local en la Mac. La RG35XX Pro queda para la sesión nocturna. DESK-03 permite repetir `--pad A01 FILE` a `--pad A04 FILE` al abrir Perform. Se mantiene una voz y las asignaciones duran la sesión. El siguiente incremento de escritorio es añadir voces independientes para que los clips puedan solaparse.

DESK-04 completado en macOS. Perform reproduce hasta cuatro one-shots simultáneos. Verificar en una sola sesión J/I/K/L, disparos dobles y repetición de un pad mientras otro suena. Debug, Release y ASan/UBSan pasaron 9/9 por preset. Pendiente escuchar la mezcla de la nueva versión.

### DESK-05

El usuario confirmó la versión de cuatro voces y pidió agrupar las pruebas manuales. Se añadió el banco A de 16 pads, grupos por tap/hold, selector de tema al iniciar y salida con Esc. El kit sintético local está en `build/perform-kit` y cubre percusión, bajos, acordes y texturas. Prueba manual conjunta pendiente para el banco completo.

El usuario confirmó el banco de 16 pads y reportó retardo percibido. Perform abre ahora con un bloque menor. En la Mac mini, SDL negoció 48 kHz, float32, estéreo y 128 frames con el kit completo. La evaluación audible del cambio queda para la siguiente prueba conjunta.

### DESK-07

El usuario confirmó la mejora de respuesta con el bloque de 128 frames. Pidió cerrar cada instancia de prueba al confirmar su funcionamiento, antes de abrir una siguiente. En la comprobación de procesos de la Mac no aparecieron instancias activas de Pocket Lo-Fi.

Guardar con `--perform-dev --pad A01 archivo.wav --save-kit DIR` y reabrir con `--perform-dev --kit DIR`. El kit de 16 pads guardado en `build/dusty-perform-kit` pasó la comprobación de arranque con audio y video dummy. Se verificó que la copia de A16 coincide byte por byte con el original. La comprobación audible de reapertura se reserva para el siguiente bloque manual.

### DESK-08

Perform tiene una primera interfaz basada en el Design Kit. Muestra los 16 pads, el grupo activo y la forma de onda real del seleccionado. Las flechas izquierda y derecha cambian la selección sin reproducir. La prueba manual conjunta incluye el kit reabierto y estas interacciones.

DESK-09 aproxima Perform al mockup Dusty Jazz. La captura del render SDL con los WAV de prueba está en `build/perform-preview/perform.png`. La cabecera usa datos reales de audio y grupo; las pestañas futuras aparecen atenuadas.

DESK-10 identificó la rasterización de DejaVu Sans Mono 2.37 del mockup. Perform usa su atlas local en tamaños 6–10 px, con soporte de medio píxel para centrado. La captura actualizada está en `build/perform-preview/perform.png`.

DESK-11 mantiene la geometría lógica de Perform y renderiza su tipografía en la salida física de 640 × 480. La ventana nativa de la Mac confirmó `PERFORM VIDEO 640 x 480`. Queda pendiente comparar en la pantalla física de la consola.

DESK-12 añade navegación entre Perform, Chop, Seq, FX, Mix, File, Projects y Settings. Se entra con clic, Tab/Shift+Tab o acordes Shift. Solo Perform tiene motor conectado. Chop reutiliza la onda del pad seleccionado. La lámina de capturas SDL está en `build/perform-preview/workspace.png`.

DESK-13 completa las 16 vistas del kit y el teclado virtual. Mockups editables en `design/mockups/`, con 128 SVG copiados byte por byte de las ocho paletas y una propuesta de teclado. Motores de vistas secundarias pendientes. Referencia visual renderizada en `build/perform-preview/secondary-screens.png`.

### DESK-14 a DESK-16 · flujo de escritorio

Seleccionar pad en Perform, abrir FILE, elegir WAV, tocar y cambiar de banco. En Projects, F1 abre el teclado virtual, Enter confirma el nombre y F2 guarda. Volver a abrir desde la lista y comprobar que se restauran nombres y sonidos. El usuario hará una sola prueba manual del bloque. Las generaciones anteriores de 16 pads se siguen leyendo desde el arranque.

DESK-17 conecta Select+L2 con la asignación WAV al pad seleccionado. En la Mac se prueba con Shift+2, flechas, Enter y K. La compilación usa las posiciones normalizadas SDL para el mando; su equivalencia física queda pendiente en la RG35XX Pro.

DESK-18 cambia la entrada rápida desde Perform a SELECT WAV, con el pad de destino fijado, confirmación por Enter/A y regreso a Perform. La pestaña FILE sigue disponible. Se repitió la prueba sintética de importación y reapertura desde el atajo.

DESK-19 añade `--data-root`, inicia SELECT WAV y FILE en `samples/` y guarda en `kits/`. La Mac de prueba usa `userdata/desktop-test` con 16 WAV. El lanzador RG35XX Pro debe proporcionar la raíz de la tarjeta después de validar montaje.

DESK-20 refresca la lista al volver a abrir SELECT WAV. Para la prueba manual de bancos, `userdata/desktop-test/samples/BANK SWITCH 6S.wav` dura seis segundos. La ventana ya abierta se conserva para proteger sus asignaciones.

Prueba manual en la Mac mini confirmada por el usuario el 30 de noviembre. El WAV sintético de seis segundos en A01 siguió sonando al cambiar al banco B y disparar otro pad. La persistencia quedó verificada el mismo día con eventos SDL automatizados en dos procesos y una carpeta descartable. El primero importó B02 y D16, nombró el kit en el teclado virtual y lo guardó desde Projects junto con A01. El segundo arrancó sin WAV asignados, abrió el kit desde Projects, confirmó los tres nombres y solicitó reproducir A01 y B02. Los tres WAV guardados conservaron los bytes originales. Pasó con SDL dummy y con el backend nativo macOS a 48 kHz, estéreo, float32 y 128 frames. Queda pendiente el gate físico de la RG35XX Pro.

### DESK-21 · Chop conectado (2026-11-30)

- Núcleo sin SDL: `src/core/sample_region.hpp` define `[start, end)` en frames de fuente y su conversión a frames de salida. `src/core/chop_editor.hpp` contiene cursor, pasos, marcadores y destino.
- Entrada: `src/ui/chop_input.hpp` traduce teclado, clic y roles del mando. Con mando, B se queda en Chop para detener o cancelar (`workspace_controller.hpp`). Los controles están en README e INPUT_UI.
- Audio: `KitPad` reúne asset compartido, región y onda de la región. `PadView` da al callback clip, inicio y fin. La preescucha usa una voz propia y una petición atómica de 64 bits. `kitBytes` cuenta cada asset una vez.
- Guardado: DESK-22 implementa el kit v2 de [ADR-019](docs/decisions/ADR-019.md), aprobado en la opción A. `wholeClipKit` decide el formato: los kits sin Chop siguen en el original. `loadKitLayout` y `prepareKitLayout` leen ambos formatos para Projects, `--kit` y `--save-kit`.
- Verificación: Debug, Release y ASan/UBSan pasaron 10/10. Los flujos SDL guionizados se ejecutaron en una copia descartable, fuera del repositorio, también con sanitizers. La salida capturada con `SDL_AUDIODRIVER=disk` coincidió muestra a muestra con la región, la preescucha detenida y el pad completo. Los casos límite se detallan en PROJECT_STATUS. Se corrigieron la onda de Chop sin WAV y la visualización en frames para pasos de un frame y regiones menores de 1 ms. No se probó la escucha humana ni la consola.

Prueba manual agrupada en la Mac (Dusty Jazz, `userdata/desktop-test`):

1. En Perform, toca A01 (J) y abre Chop con Shift+I.
2. Mueve el cursor con las flechas y marca con I el inicio y el fin. Preescucha con L: debe sonar solo la región. K detiene.
3. Pulsa J, elige A02 con las flechas y confirma con L. Vuelve con Shift+J y toca A02 (I): debe sonar la región. A01 sigue completo.
4. En Projects, F1 para nombrar y F2 para guardar. Cierra la app, vuelve a abrirla y abre el kit desde Projects: A02 debe sonar como la región.

### DESK-23 · Pitch por pad (2026-11-30)

- `src/core/pitch.hpp`: rango ±24 y tabla en punto fijo 32.32. `PadView.step` lleva el paso al callback. Las voces y la preescucha avanzan en punto fijo con Hermite acotado a `[start, end)`. Pitch 0 copia muestras exactas.
- `KitPad.pitch` se guarda en el kit v3 de [ADR-020](docs/decisions/ADR-020.md), aprobada. El guardado elige el formato mínimo: clásico, v2 o v3.
- Chop: 2/4 (L2/R2) cambian el pitch. Al asignar, el destino puede ser el propio pad (`UPDATE A01 REGION AND PITCH`).
- Prueba manual: corta una región, asígnala a A02 con +12 y a A03 con −12, y toca ambos pads. Guarda el kit, reábrelo y repite.
- Pendiente: medir CPU con 64 voces en la RG35XX Pro y decidir el perfil Eco con interpolación lineal.

### DESK-24 · Reverse y loop (2026-11-30)

- `PadView` lleva `reverse` y `loop`. La voz avanza en orden de reproducción relativo a la región. En loop, la posición vuelve al inicio con su fracción y los vecinos de Hermite dan la vuelta a la región.
- Un trigger sobre un pad en loop que ya suena lo detiene (`PadVoices::voiceActive`).
- La palabra de preescucha empaqueta la longitud menos uno y los dos modos.
- `ChopParam` (STEP, PITCH, REV, LOOP): arriba/abajo eligen el parámetro y L2/R2 (2/4) cambian su valor.
- Kit v4 de [ADR-021](docs/decisions/ADR-021.md), aprobada, con un sexto campo `-`/`R`/`L`/`RL`. El guardado elige el formato mínimo.
- Prueba manual: en Chop, baja a REV o LOOP, actívalo con 4 y preescucha con L (K detiene el loop). Asigna la región a varios pads, tócalos en Perform y vuelve a pulsar un pad en loop para pararlo. Después guarda y reabre el kit.
- Pendiente: el modo gate, que requiere enviar al audio el evento de soltar, el choke y el pánico global. Se implementaron en DESK-25.

### DESK-25 · Gate, choke y pánico (2026-11-30)

- `src/core/audio_command.hpp` contiene `SpscQueue`, `AudioCommand` y `HoldGesture`.
- `AudioOutput::triggerPad` devuelve el identificador del trigger, o 0 si se rechaza. `releasePad` nunca pierde un release: si no cabe en la cola, usa el respaldo. `panic()` dispara el fundido general. Los contadores son `rejectedTriggers` y `fallbackReleases`.
- `PadVoices` tiene `trigger`, `release` y `panic`. Todos los fundidos duran `releaseFadeFrames` (96 frames).
- `PerformPadInput::takeReleases` informa del pad original de cada suelta. La ventana guarda el identificador de cada pad mantenido y vacía los releases en cada iteración.
- Start se traduce a Espacio; `startHold` despierta el bucle cada 16 ms mientras está mantenido.
- Chop tiene GATE y CHOKE (0–16). Kit v5 de [ADR-022](docs/decisions/ADR-022.md), aprobada.
- Prueba manual:
  - Pon GATE en un pad y mantenlo: debe sonar solo mientras está pulsado, también si cambias de banco.
  - Pon dos pads en CHOKE 1 y tócalos seguidos: el segundo corta al primero.
  - Mantén Espacio 0,5 s con varios pads sonando: todo se apaga.
  - Guarda el kit, reábrelo y repite.

### DESK-26 · Cortes, zoom y undo (2026-11-30)

- `ChopEditor` añade `slices`, `slice(i)`, `sliceAt`, `targetsFit`, el zoom con `viewStart`/`viewLength` y el historial `undo`/`redo` (`Snapshot`, 32 pasos).
- `chop_input.hpp` atiende Select+Arriba/Abajo y convierte los clics según la vista ampliada.
- La ventana dibuja los límites de cada corte y la onda de la vista, asigna los cortes en bloque y preescucha el corte bajo el cursor.
- Sin cambio de formato: los cortes se guardan como regiones v2/v3/v4/v5 según sus parámetros.
- La prueba manual agrupada de DESK-21 a 26 se automatizó a petición del usuario; los resultados están en PROJECT_STATUS.

### DESK-27 · Secuenciador (2026-11-30)

- `src/core/sequencer.hpp` contiene `Pattern`, `swungTime` y `SequencerClock`, sin SDL. `renderSequenced` en `wav_clip` dispara golpes exactos dentro del bloque.
- `AudioOutput` tiene `submitPattern` (dos ranuras), `play`/`stopTransport`, y `playing`/`playStep` publicados por el callback.
- `src/ui/seq_input.hpp` atiende la entrada de SEQ. La ventana mantiene la copia de edición, reintenta la publicación si hay una pendiente, redibuja el cabezal y trata Start corto como play/stop.
- El archivo `pattern` del kit sigue [ADR-023](docs/decisions/ADR-023.md). Projects, `--kit` y `--save-kit` lo conservan.
- Prueba manual: en SEQ (Shift+K) pon pasos con L, sube el BPM con I y flechas, reproduce con Espacio corto, guarda, reabre y reproduce de nuevo.
- Siguiente en 0.3: grabación en vivo/overdub con cuantización (hecho en DESK-28), microtiming, varios compases y patrones, y aplicar la velocity.

### DESK-28 · Grabación en vivo (2026-11-30)

- `AudioOutput::setRecording`/`popRecorded`/`droppedRecords`. El callback empuja `RecordedHit {pad, time}` a la cola de retorno y guarda `liveUntil_` para no duplicar el golpe en la misma pasada.
- `quantizeTick` (núcleo), `Pattern::hasInStep`/`clearStep`, `SequencerClock::position`/`frameOfTicks`.
- La ventana arma REC con Shift+Espacio, vacía los golpes grabados en cada iteración, los cuantiza con `SeqCursor::quantize` y retrasa el play hasta publicar la última edición (`playRequested`).
- Prueba manual (DESK-28): en SEQ pon un paso de referencia y sube el BPM. Arma REC con Shift+Espacio, da play con Espacio, toca pads en Perform y escucha cómo se repiten cuantizados en el compás siguiente. Después guarda y reabre. El harness (`harness_full.py` en el scratchpad de la sesión) es descartable y no forma parte del repositorio. Siguen pendientes la escucha humana, la entrada física y la consola.

### DESK-29 · Compases y velocity (2026-11-30)

- `Pattern::setBars`, `velocityInStep` y `adjustVelocity`, y `maxBars = 4`. `PadVoices::trigger` recibe la velocity: `Voice::level` es `velocity / 100`. `renderSequenced` pasa la velocity de cada evento.
- `SeqCursor::bar` y `absoluteStep()`. 1/3 cambian de compás, 2/4 la velocity, y BARS está en X EDIT.
- El lector del patrón admite ticks de 5 dígitos.
- Prueba manual: en SEQ, X hasta BARS y sube a 2. Cambia de compás con 3, pon pasos, baja la velocity de uno con 2, reproduce, guarda y reabre.

### DESK-30 y DESK-31 · Microtiming y 16 patrones (2026-11-30)

- `SequenceEvent::micro`, `Pattern::microInStep`/`nudge`, `playTime` y `quantizeHit` (sustituye a `quantizeTick`). `SequencerClock` ordena los golpes por tiempo real (`order_`, sin heap) y tiene `nextBarFrame`/`switchTo`.
- `AudioOutput::submitPattern(pattern, atNextBar)`: el callback retiene el patrón marcado y `renderSequenced(..., next)` cambia en la línea de compás. Un compás que cae justo en el final del bloque cambia al terminarlo (`<=`); no cambiar a `<`, que salta los compases alineados.
- La ventana guarda 16 patrones (`patterns`, `playingPattern`, `switchQueued`, `awaitingSwitch`). `loadKitPatterns` y `savePerformAssets` leen y escriben `pattern` y `pattern-NN`.
- `SeqField::Nudge`/`Pattern` en X EDIT. La cabecera muestra el tempo del patrón que suena y `PTNaa>bb` mientras espera el cambio.
- Prueba manual: en SEQ pon golpes en PTN01, sube el swing y mueve uno con NUDGE. Con X hasta PTN pasa a PTN02, pon otros golpes y cambia el BPM. Vuelve a PTN01, dale play y elige PTN02 a mitad de compás: debe entrar al empezar el siguiente. Graba con Q 50 %, guarda y reabre. El harness (`harness_ptn.py` y `ptn/analyze.py` en el scratchpad de la sesión) es descartable.

### DESK-32 · Copiar y vaciar patrones

En SEQ, pulsa I/X hasta COPY. Con L/A abre el destino, elige otra ranura y confirma. Prueba cancelar con K/B sobre un destino ocupado y confirma que sus golpes se conservan. Repite, acepta el reemplazo y comprueba tempo, swing, compases, velocity y NUDGE. En CLEAR, prueba cancelar y luego confirmar. Comprueba que la ranura conserva BPM, swing y compases hasta reabrir. Con el transporte en marcha, CLEAR sobre la ranura activa y COPY hacia una ranura activa o en cola deben mostrar STOP TRANSPORT FIRST. Guarda un kit nuevo, reábrelo y verifica la copia y la ranura vacía.

Verificación de esta sesión: `git diff --check`. Build y CTest de los tres presets, escucha y consola pendientes. Siguiente hito propuesto: ADR-026.

### DESK-33 · Cadena temporal en SONG

Prepara dos patrones con golpes y distinto tempo. En SEQ abre SONG con F1 o con J/Y desde PTN. Añade una cadena PTN01, PTN02, PTN01 y pulsa Start. Comprueba que cada entrada dura todos sus compases, que el orden se repite y que puedes detener la cadena desde Perform. Añade una ranura vacía, cancela un borrado, confirma otro y comprueba que una edición durante play se oye en el siguiente arranque. Al abrir otro kit, SONG debe quedar vacío.

`git diff --check` pasó y Python verificó 110 fronteras de compás a 110 BPM. Build y CTest pendientes. El protocolo de medición de latencia del siguiente hito está en SEQUENCER.

### DESK-34 · Analizador de latencia

Preparar un WAV PCM16 estéreo según SEQUENCER y ejecutar `python3 tools/measure_latency.py captura.wav`. Conservar la configuración, los umbrales y el informe por dispositivo. Pruebas sintéticas y negativas 4/4 con `python3 -B -m unittest discover -s tools -p test_measure_latency.py`. Falta la captura física en reloj común y separar el retraso del software.

La sonda de software se habilita con `--perform-dev --latency-probe`. Al cerrar imprime backend, bloque, frames, cota de espera y descartes. El comando y el método de interpretación están en SEQUENCER. El build, CTest y mediciones de la sonda están pendientes. El siguiente cambio se propuso en ADR-027.

### DESK-35 · Compensación de posición de REC

El callback entrega la posición corregida antes de Q y la identidad del snapshot que recibió cada disparo. La compensación de la aplicación sigue en cero hasta calibrar. Pendientes build, CTest y mediciones con referencia musical a Q 0 %. Siguiente propuesta: guardar y reabrir la cadena de SONG en ADR-028.

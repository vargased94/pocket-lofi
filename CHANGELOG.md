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

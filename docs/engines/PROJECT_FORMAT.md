# Formato preliminar v1
JSON UTF-8. project.json: schemaVersion, id UUID, name, tempo, timeSignature [4,4], sampleRate, activeBank, activePattern, storageMode, tags, generation. Asset registry: id, relativePath, contentHash, sourceRate, channels, frameCount. Pad: padId, sampleId, startFrame, endFrame, pitch, reverse, loop, volumeDb, soundProfile. Pattern: id, bars, events (id,padId,tick,microOffset,velocity,durationTicks). Mixer: canales y rutas; FX: tipo, versión, parámetros, bypass. Presets usados se congelan en proyecto. Validar referencias, números finitos, rangos, IDs únicos y límites antes de publicar runtime. Campos exactos y JSON Schema ejecutable se fijarán con primeras implementaciones; no declarar compatibilidad v1 estable aún.

## Formato implementado del kit: cambios de SMP-01 y SMP-02

Para la 1.0 el proyecto es el kit de texto descrito en STORAGE.md (ADR-019 a ADR-034); el JSON de arriba sigue siendo preliminar. Esta sección recoge solo lo que cambiaron [ADR-035](../decisions/ADR-035.md) a [ADR-039](../decisions/ADR-039.md). El guardado sigue eligiendo el formato mínimo y los builds anteriores rechazan las versiones nuevas con un error explícito.

### Assets WAV (ADR-035, ADR-036)

- **Límites.** Hasta 30 s por WAV, archivo de hasta 12 MiB y clip convertido de hasta 12 MiB. El formato del kit no cambia, pero un kit con WAV por encima de los límites anteriores (1 MiB o 10 s) no abre en una versión anterior.
- **PCM24.** Se aceptan PCM de 16 y 24 bit, con etiqueta 1 o `WAVE_FORMAT_EXTENSIBLE` con subformato PCM. Un asset PCM24 se guarda **tal cual**, copiado byte a byte en `samples/SNN.wav`, y vuelve a abrirse igual. No cambia la versión del kit; un build anterior rechaza ese WAV.
- **Tomas nuevas en la biblioteca.** Además de `REC-NNN.wav` (resample), la carpeta `samples/` de datos recibe `SKIP-NNN.wav` (skip-back del master, ADR-036) y `FLAT-NNN.wav` (aplanar pad, ADR-038). Son WAV PCM16 estéreo a la tasa de la sesión, con el primer número libre de 001 a 999. Se escriben a un temporal y se renombran, así que nunca sobrescriben. Al guardar el kit, cada toma es un asset más (`samples/SNN.wav`) y su nombre original va en `SNN.wav.name`.

### Kit versión 9: color de pad (ADR-039)

- **Cabecera.** `format` contiene `pocket-lofi-kit 9`.
- **Línea de pad.** La de v8 más un **noveno campo**: un dígito de 0 (sin color) a 6. Por ejemplo, `A01 S01 0 4800 0 - 0 C 4`.
- **Cuándo se escribe.** Solo si algún pad tiene color; si no, se mantiene la versión mínima (8 con perfiles, 7 con `mixer`, etc.). Como v7 y v8, admite `fx` y `mixer`.
- **Se rechaza:** un color fuera de 0–6 (`7`, `12`), la falta del noveno campo en v9 y un noveno campo en v8.

### Archivo `mixer` versión 4: ducking (ADR-039)

- **Contenido.** La versión 3 (pads con bus y líneas `BUSA`…`BUSC`) más una última línea:

  ```text
  DUCK CLAVE|- LIBERACION A B C
  DUCK A01 150 60 0 100
  ```

  `CLAVE` es el pad que dispara (A01–D16) o `-`; `LIBERACION` es 60, 100, 150, 200, 250, 300, 400 o 500 ms; `A B C` son las profundidades de 0 a 100 %. El ejemplo usa A01 como clave, 150 ms, y baja el bus A al 60 % y el C al 100 %.
- **Cuándo se escribe.** Solo si el ducking no es neutro (neutro: sin clave, 200 ms y las tres profundidades a 0). Si no, se mantienen las versiones 3, 2 o 1. Las líneas BUS no repiten la profundidad.
- **Se rechaza:**
  - una v4 sin DUCK o con DUCK neutro (`DUCK - 200 0 0 0`);
  - una liberación fuera de la lista (`120`);
  - una profundidad mayor de 100;
  - un pad desconocido (`E01`) o un campo de menos;
  - líneas después de DUCK o un DUCK repetido;
  - DUCK en una v3.

### Archivo `fx`: DJFX 0–10 (ADR-038)

La clave `djfx` de `pocket-lofi-fx 2` admite ahora de 0 a 10: 6 TAPE STOP, 7 HALF TIME y 8–10 RPT 1/4, 1/8 y 1/16. La versión del archivo no cambia. Los builds anteriores rechazan `djfx` de 6 a 10; los kits con modos 0–5 no cambian.

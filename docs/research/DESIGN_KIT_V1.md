# Design Kit v1 — revisión KIT-01

Fecha: 2026-12-02. Carpeta revisada: `Pocket-LoFi-Design-Kit-v1/`, versionada en el repositorio. Solo se hizo revisión documental: no se movió ni se modificó ningún archivo del kit.

**Precedencia.** `MASTER_SPECIFICATION.md` dice que el kit «prevalece sobre legacy y ADR históricos». Se aplica la regla de `DESIGN_KIT_V7.md`: el repositorio, sus ADR aprobadas y AGENTS.md prevalecen sobre el kit. Lo útil del kit entra mediante tareas y, si cambia un contrato, mediante una ADR nueva.

## Integridad

- **Recuento.** En disco hay **577 archivos**. `MANIFEST.json` lista 592 entradas, que serían 593 contando el propio manifiesto.
- **Faltan los 16 WAV** de `assets/samples/development/plf-01…16.wav`. Solo están sus metadatos JSON, y el `.gitignore` del kit excluye `*.wav`. Se pueden regenerar con `tools/sound-generator/generate.py` del kit: usa una semilla fija, pero necesita NumPy sin versión fijada.
- **Hashes.** Los otros 576 archivos coinciden con su SHA-256 (comprobación del agente de inventario).
- **Validador.** El `tools/validate.py` del kit falla tal cual por los WAV ausentes.

## Inventario

| Carpeta | Archivos | Contenido |
|---|---|---|
| raíz | 10 | MASTER_SPECIFICATION, CONSOLIDATION_REPORT, PENDING, VALIDATION_REPORT, reglas para agentes y manifiesto |
| `docs/` | 53 | Copia de VISION, SYSTEM, ADR-001…019 y engines; documentos nuevos de ux, sound-design, midi, power, deployment, recording, testing y brand, además de REALTIME y GROOVE_LIBRARY |
| `design/` | 389 | 8 temas × 16 pantallas en SVG, capturas PNG de 320 × 240 y 640 × 480, logo, `tokens/layout.json`, `interactions/controls.json` y prototipo HTML offline |
| `assets/` | 46 | 8 temas, 16 metadatos de sample, 1 kit, 4 patrones, 2 grooves, 8 presets de FX, 4 perfiles de sonido, MIDI y grabación |
| `schemas/` | 18 | JSON Schema 2020-12 iniciales |
| `config/` | 2 | Ajustes por defecto y perfil de la RG35XX Pro |
| `legacy/` | 49 | Copia del proyecto anterior al kit |
| `integration/` | 5 | Guía de integración y prompts |
| `tests/`, `tools/`, `scripts/`, `packaging/` | 2 + 2 + 1 + 1 | Plan de aceptación, validador, generador de samples, `platform-probe.sh` y una nota de empaquetado |

## Adoptado (ya está en el proyecto)

- **Temas.** Las ocho paletas coinciden con `assets/themes/*.json`; solo cambia el campo `schemaVersion` por `version`.
- **Mockups.** Los 128 SVG de `design/mockups/` son idénticos. El proyecto añade `virtual-keyboard.svg`.
- **Documentación base.** VISION, SYSTEM, ADR-001…017 y las líneas base de SAMPLER, STORAGE, DSP y MIXER son idénticos a los vigentes, que añaden secciones de estado.
- **Controles.** Hold de 200 ms y zona muerta del 12 % (`config/devices/rg35xxpro.json`).
- **Modelo musical.** Pitch ±24 (ADR-020), 16 grupos de choke, 16 patrones de 1–4 compases (ADR-024) y regiones `[start,end)` (ADR-019).
- **Perfiles de sonido.** Dusty12 corresponde a VINTAGE y Pocket8 a DIGITAL (ADR-032), con valores propios.
- **Presets de FX.** Hay cinco de los ocho nombres en `src/ui/fx_presets.hpp`, con el modelo de parámetros del proyecto.

## Experimental (útil, todavía no está en el proyecto)

| Material del kit | Uso propuesto |
|---|---|
| `scripts/diagnostics/platform-probe.sh` | Base para un diagnóstico de la consola (CON/S0-01): uname, meminfo, asound, aplay y df. El lanzador del ensayo ya registra parte de esto. |
| `docs/ux/ERROR_STATES.md` | Casos para recuperación: sample faltante (relink), TF2 ausente, disco lleno y desconexión. |
| `docs/ux/INTERACTION_RULES.md` | Repetición de navegación de 300/70 ms, que la app no implementa. Candidata a INPUT_UI. |
| `docs/ux/DESIGN_SYSTEM.md`, `design/tokens/layout.json` | Referencia al revisar pantallas nuevas. |
| `design/screenshots/*.png` | Referencia de regresión visual. Los glifos se rasterizaron con una fuente del sistema no identificada. |
| FACTORY_LIBRARY, FACTORY_PRESETS, GROOVE_LIBRARY, `assets/grooves/` | Backlog de contenido. Los grooves con offsets por pista son más ricos que los seis de swing actuales. |
| MIDI, EXTERNAL_AUDIO_SAMPLING, POWER_MANAGEMENT, DEPLOYMENT | Después de la 1.0, como indica ROADMAP. |
| `schemas/`, `tools/validate.py` | Base para cuando exista `project.json` (después de la 1.0, ADR-034). Necesita jsonschema y Pillow. |
| `docs/brand/`, `design/artwork/logo.svg` | Marca. El logo no está verificado como marca registrada. |

## Histórico (sustituido)

- **`legacy/`.** Lo sustituye el repositorio actual.
- **ADR-018 del kit**, con la licencia MIT «propuesta». La sustituye `docs/decisions/ADR-018.md`, aprobada.
- **ADR-019 del kit** («Consolidación v1»). Choca de número con la ADR-019 vigente (regiones de Chop): se cita como «ADR-019 del kit».
- **Formato de proyecto.** `PROJECT_FORMAT.md`, `schemas/project|pad|pattern|kit` y `.plf` en JSON los sustituyen ADR-034 (proyecto = kit, `.plkit`), `pocket-lofi-kit 8` (ADR-032) y `mixer 3` (ADR-033).
- **`packaging/README.md`.** Lo sustituye `packaging/portmaster/`.
- **`integration/`.** Lo sustituyen AGENTS.md y las tareas.
- **ROADMAP y MANUAL del kit.** Los sustituyen los vigentes.

## Conflictos y resolución

| # | Kit | Vigente | Resolución |
|---|---|---|---|
| 1 | Precedencia del kit | Repositorio > kit | Prevalece el repositorio |
| 2 | 128 frames «solo pruebas» y Balanced de 512 | Perform pide 128 y cae a 256/512 (README); SYSTEM.md dice 512 | Prevalece el código. **Pendiente:** alinear SYSTEM.md con README tras medir en la consola (CON-06/S0-08) |
| 3 | Prueba de 60 min sin underruns | 30 min (SYSTEM.md, S0-08) | Prevalece S0-08 |
| 4 | Pool de 256 MiB | 120 MiB por kit (SAMPLER.md) | Prevalece SAMPLER. La ADR-035 usa el presupuesto del kit como referencia |
| 5 | 32 voces Balanced | Una voz por pad, 64 en total | Prevalece SAMPLER. Falta medir la carga de 64 voces en la consola |
| 6 | Limitador a −1 dBFS | Techo de 0 dBFS (DSP.md, `master_fx.hpp`) | Prevalece DSP. Si se quiere margen para true peak, ADR nueva |
| 7 | 24 tipos de FX, 8 slots y 2 por bus | Cadena master fija; buses VOL/FILTER/DRIVE (ADR-033) | Prevalece ADR-033 |
| 8 | MIX: A mute, B solo, X route | A mute, X solo (MANUAL) | Prevalece el MANUAL. El kit además se contradice |
| 9 | Select + izquierda/derecha cambia de banco | Select + derecha abre SYSTEM, + izquierda MIDI y + abajo POWER (MANUAL); GROOVE también se abre con Select + izquierda (INPUT_UI) | Prevalece el MANUAL. **Pendiente:** `INPUT_UI.md` (línea 4) aún dice «+Left/Right banco» y «+Down Redo» |
| 10 | Cinco generaciones; `retainedGenerations: 5` | Tres ranuras rotativas (ADR-034, STORAGE.md) | Prevalece ADR-034. **Pendiente:** `config/defaults/settings.json` del proyecto también dice 5 |
| 11 | `PocketLoFi/{projects,…,database}` | `DATA/{samples,kits,exports,imports,recovery,…}` | Prevalece STORAGE.md |
| 12 | Samples PCM24 de 48 kHz | Solo PCM16 (`wav_clip.cpp`) | Los samples del kit se rechazarían. PCM24 queda fuera de ADR-035 y necesita su propia tarea |
| 13 | `theme.schema.json` exige `schemaVersion` | Los temas usan `version` | El esquema del kit es histórico |
| 14 | Dusty12 con LP de 10 k y ruido −72; Underground; Warm Tape | CLEAN/VINTAGE/DIGITAL/ANALOG (ADR-032) | Prevalece ADR-032 |
| 15 | MIDI clock en 0.3; skip-back en 0.5 | MIDI fuera de la 1.0 | Prevalece ROADMAP |
| 16 | `settings.json` del kit sin `audio`, que su propio esquema exige | — | Defecto interno del kit |

## Licencias y procedencia

- **Fuentes.** El kit no trae fuentes y su licencia tipográfica está pendiente (PENDING). El proyecto usa DejaVu 2.37 con licencia y SHA.
- **Samples.** CC0 «intended», con licencia por confirmar. Los WAV no están: cualquier sample derivado necesita su registro de procedencia, como en DEMO-03.
- **Arte.** `design/` no tiene archivo de licencia. ADR-018 cubre código y documentación originales, pero no menciona el arte.
- **Marcas.** Los IDs `akai-classic` y `game-boy` (también los usa el proyecto) y las referencias a PO-33, EP-133 y SP-404: revisar antes de publicar.
- **Código de terceros.** No hay. `docs/research/REFERENCES.md` del kit cita proyectos GPLv3 y Airwindows solo como conceptos: no copiar código.

## Pendientes derivados

1. Alinear `SYSTEM.md` (512) con el bloque real de Perform (128 → 256 → 512) tras medir en la consola.
2. Corregir `INPUT_UI.md` (Select + izquierda/derecha) y `config/defaults/settings.json` (`retainedGenerations`) con lo aprobado. Es documentación y configuración; confirmar antes de tocar `settings.json`.
3. Decidir si `platform-probe.sh` se adapta al lanzador de la consola.
4. Evaluar la repetición de navegación de 300/70 ms y los estados de error de `ERROR_STATES.md` como tareas de UI.
5. Aclarar la licencia del arte (`design/`) en ADR-018 o en un README de `design/`.
6. ADR-035 (samples de hasta 30 s): aprobada e implementada en SMP-01.

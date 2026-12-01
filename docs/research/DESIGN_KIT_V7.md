# Design Kit v7 — análisis e integración

Fecha: 2026-11-30. Archivo revisado: `Pocket-LoFi-Autonomous-Sound-Lab-Design-Kit-v7-FINAL.zip` (61 entradas, 167 KB, solo texto y JSON). El kit se conserva **fuera del repositorio**, como pide su propio README; este documento resume lo que contiene, qué se adoptó y qué queda pendiente. El repositorio y AGENTS.md prevalecen sobre el kit.

## Integridad

Los 60 archivos listados en `MANIFEST.sha256` coinciden con su SHA-256. No incluye WAV, binarios ni código ejecutable. Todos sus resultados figuran como NOT RUN.

## Contenido por sección

| Sección | Contenido | Estado en el proyecto |
|---|---|---|
| 00 START-HERE | README, consolidación de contradicciones, notas v2–v7 | Leído. Su orden de precedencia (repo > kit) se respeta. |
| 01 Virtual Hardware | VM Debian ARM64 en UTM, gates A–D, paridad con la consola | Sustituido por OrbStack + Debian 11 arm64 para compilar y probar (ver abajo). |
| 02 Virtual Gamepad | Daemon uinput/evdev, contrato de aceptación del mando | Sustituido por un mando virtual SDL en el arnés E2E (QA-02). |
| 03 Automation Bridge | Contrato CLI/SSH/MCP, sesión, black box vs white box | Cubierto en parte por `pocket-lofi-e2e` (local, sin red). CLI/MCP no implementados. |
| 04 Operator Skill | Mapa de 48 controles fijado al commit 670f7f5, auditoría, recuperación, OP-01–12 | Mapa verificado en ejecución con mando virtual (ver tabla de controles). |
| 05 Producer Skill | Música, groove, producción, 24 flujos, 24 ejercicios de sampling, 32 procesos, 16 recetas de mezcla | Usado para las demos de beat. Procesos con FX/mixer/resampling marcados como futuros. |
| 06 Musical Recipes | 64 patrones de batería (8 estilos, 70–98 BPM), 48 progresiones (12 tonalidades), 8 recetas | DR-001, DR-010, «Jazz Lo-Fi» y «Dusty Boom Bap» usados en demos. Ninguno validado por escucha salvo las demos. |
| 07 Audio Quality | DSP, medición, escucha A/B, informe de sesión | Métricas usadas: pico, RMS por ventana, NaN/Inf, recorte, onsets, canales. LUFS/true peak pendientes. |
| 08 Testing Protocols | AQ-01–15, Beat 001 v2, escenarios 001–010 | Beat 001 ejecutado por mando (ver demos). AQ con FX/resampling bloqueadas. |
| 09 Legal | Política v6, registro, release gate, fuentes CC0, autoría con IA (México), plantilla de registro de assets | Política aplicada al elegir VCSL (CC0). Registros por WAV con la plantilla: **pendiente** por decisión del usuario. |
| 10 Implementation Playbook | Prompts, setup Mac, roadmap VHL-001–007 | Roadmap usado como guía; los gates se reinterpretaron con las herramientas reales. |
| 11 ADR-LOG | Decisiones propuestas del laboratorio | Ninguna se adoptó como ADR del repositorio. |
| 12 Research Sources | Fuentes técnicas, legales y de repositorio | Ver `docs/research/REFERENCES.md`. |

## Hallazgos que cambiaron el proyecto

- **Firmware**: el kit confirma muOS 2606.0 Andromeda, kernel 4.9.170, aarch64, 640 × 480 (ya registrado en HANDOFF). El usuario confirmó muOS. Base de CON-01.
- **Rutas por mando**: el kit marcaba como no demostrada la reapertura de kits sin teclado. Se probó con el mando virtual: Projects Y nombre, A letra, Start confirma, X guarda y A abre (QA-02).
- **L2/R2 como ejes**: se verificó que los gatillos analógicos SDL cambian de grupo en Perform.
- **Salida sin teclado**: no había forma de salir con el mando. Menu equivale ahora a Esc (DESK-38). gptokeyb no se usa en el port porque su Select+Start chocaría con REC.
- **Persistencia de SONG**: el kit la daba por no confirmada; se implementó con ADR-028 (DESK-36).

## Decisiones de laboratorio

| Kit v7 | Decisión tomada | Motivo |
|---|---|---|
| VM UTM Debian ARM64 | OrbStack (instalado con autorización) y Debian 11 arm64 | Arranque por CLI, arm64 nativo en Apple Silicon, glibc 2.31 compatible con muOS. No emula el H700. |
| Daemon uinput + python-evdev | Mando virtual SDL (`SDL_JoystickAttachVirtual`) en `tests/e2e/window_driver.cpp` | Funciona en macOS y Linux sin root ni `/dev/uinput`. No prueba el kernel ni evdev. |
| Captura por monitor del servidor de audio | `SDL_AUDIODRIVER=disk` y `tools/e2e_onsets.py` | Captura exacta al frame del motor; no sustituye una captura física. |
| Skills instaladas en `.claude/skills` | No instaladas | Sus referencias se usaron directamente desde el kit; instalarlas requiere revisar rutas (playbook). |

## Controles verificados en ejecución (mando virtual)

Perform Y/X/B/A pads; L1/L2/R1/R2 grupos (L2/R2 como ejes); cruceta selección; Select+L2 SELECT WAV; Select+B SEQ; Select+R1 Projects; SEQ A/B/Y/X, L1/R1 compás, L2/R2 velocity; campo PTN + Y abre SONG; SONG A/izq/der; Start transporte; Projects Y/A/Start/X y A para abrir; Menu atrás y salir. Sin validar: mapeo de botones físicos de la RG35XX Pro, Start largo (pánico) por mando, desconexión con gate activo (OP-11).

## Pendientes derivados del kit

- Registros de procedencia por WAV con `asset-record-template.json` (legal v6) para los samples de prueba del port y las demos.
- AQ-02/03 (afinación y aliasing del pitch Hermite), AQ-11 (30 min en consola), LUFS y true peak.
- FX, mixer, resampling y exportación WAV (roadmap 0.4–0.5): la mitad de las recetas del Producer Skill dependen de ellos.
- Integración del Design Kit v1 (KIT-01) sigue abierta.

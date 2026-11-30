# Pocket Lo-Fi
Sampler portátil offline para Anbernic RG35XX Pro, inspirado en el flujo SP-404 y la estética M8/Game Boy. Identidad y DSP originales. Proyecto en fase de especificación, sin código ejecutable todavía.

## Inicio
1. Leer AGENTS.md (también aplica a Claude Code).
2. Leer docs/VISION.md, docs/architecture/SYSTEM.md y docs/development/ROADMAP.md.
3. Ejecutar únicamente el Sprint 0 de docs/development/SPRINT_0.md.
4. Registrar firmware, ABI, audio y controles reales antes de prometer compatibilidad.

Objetivo: C++20, CMake, SDL2, desktop primero y Linux ARM según ABI comprobado. Licencia MIT propuesta, pendiente de decisión y auditoría. No se incluyen samples comerciales ni código de terceros.

Las filosofías híbridas de controles, sampling, groove, FX, mixer, storage y arquitectura están aprobadas. Los valores numéricos y dependencias son objetivos revisables mediante ADR. Ver docs/decisions/README.md. Los comandos de compilación documentados son contratos futuros, no comandos disponibles aún.

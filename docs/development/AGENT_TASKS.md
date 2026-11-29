# Prompts de arranque
## Codex / Claude Code — primera tarea
Lee AGENTS.md, README.md, docs/architecture/SYSTEM.md, docs/development/SPRINT_0.md y ADRs. Inspecciona el entorno y el repositorio. Propón plan para S0-02 únicamente (o S0-01 si tienes acceso físico autorizado). Implementa el mínimo CMake/C++20 y prueba headless, sin DSP ni UI avanzada. No asumas ABI ni instales dependencias globales sin permiso. Ejecuta pruebas disponibles y reporta resultados, archivos y bloqueos. Detente antes de siguiente tarea.

## Revisión independiente
Revisa el diff del sprint activo contra AGENTS y especificaciones. Busca carreras, heap en callback, errores de límites, dependencia circular, licencias y pruebas insuficientes. Prioriza hallazgos verificables; no reescribas el proyecto. No afirmar ejecución de pruebas no realizadas.

## Coordinación
Un agente implementa una tarea; otro revisa diff. No editar simultáneamente los mismos archivos. Registrar ADR para cambios de contrato; mantener sprint y pruebas como fuente de verdad.

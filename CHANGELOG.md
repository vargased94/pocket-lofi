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

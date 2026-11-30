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

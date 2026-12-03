# Instrucciones obligatorias para agentes
- Leer README, VISION, SYSTEM, ROADMAP, ADRs y especificación del módulo antes de editar. Trabajar en un hito pequeño; no implementar todo el roadmap.
- Preservar identidad retro pixel art, ocho temas, operación offline y controles físicos. No introducir webview, servicios remotos ni telemetría externa.
- C++20 y CMake; núcleo sin SDL/SQLite/UI. Dependencias nuevas requieren justificación, licencia y versión fijada. No copiar DSP propietario ni código GPL a un proyecto MIT sin resolver licencia.
- Callback: no heap (incluida destrucción), mutex, I/O, logs, espera, SQLite ni llamadas de duración no acotada. Preparar buffers fuera del callback. Colas acotadas, productor único; documentar overflow y vida útil. No usar shared_ptr si su último release puede liberar en audio.
- Reloj musical por frames; eventos dentro del bloque, sin timers UI. No sacrificar audio por renderizado o disco.
- Edición no destructiva; guardado por generaciones; no borrar recursos referenciados. Validar entradas y paquetes.
- Añadir pruebas deterministas para cada cambio musical; no modificar expectativas para ocultar fallos. Ejecutar build/test disponibles y reportar comandos y resultados reales. No afirmar pruebas físicas no realizadas.
- Documentación bilingüe: README, MANUAL, WORKFLOW, BEAT_DEMOS, ACCEPTANCE_1_0, VISION, ROADMAP, SYSTEM, TESTING, las guías de PortMaster y e2e, design y fuentes tienen versión principal en inglés y copia `NOMBRE.es.md`. Actualizar ambas en el mismo cambio. `PORT_README.md` viaja en inglés dentro del port.
- Mantener cambios ajenos; no hacer commits, push, publicar ni borrar datos sin autorización. No introducir secretos ni rutas personales.
- Antes de cambiar contratos aprobados, proponer ADR con impacto y solicitar aprobación. Actualizar documentación junto al código.

## Definition of done
Código pequeño y revisable, pruebas positivas y negativas, compilación limpia, documentación actualizada, riesgos y pruebas pendientes declarados. Para audio: verificar límites, NaN/Inf, ausencia de asignación en callback y regresiones. Para hardware: registrar firmware, configuración y mediciones. Si falta una herramienta, informar; no inventar resultados.

## Entrega por tarea
Resumen, archivos modificados, pruebas ejecutadas, resultados, decisiones y bloqueos. Detenerse al cumplir el alcance.

## Selección de modelos
Antes de cada tarea, evaluar alcance, complejidad y riesgo. Usar como referencia los modelos y niveles que muestre el cliente para la cuenta de ChatGPT Plus.

| Tipo de tarea | Punto de partida | Escalar cuando |
|---|---|---|
| Documentación, inventario y cambios pequeños | Luna Medium o Sol Medium | Sol High si hay decisiones cruzadas o diagnóstico ambiguo. |
| UI, CMake, implementación cotidiana y pruebas | Sol Medium para cambios acotados, Sol High para integración | Astra High si persiste un problema complejo con evidencia reproducible. |
| Arquitectura, almacenamiento y compatibilidad ARM | Sol High | Astra High para decisiones de contrato, recuperación o incompatibilidades de ABI que requieran revisión específica. |
| Audio en tiempo real, DSP, secuenciador, concurrencia y memoria | Sol High para incrementos con contrato claro | Astra High para revisar temporización, límites, concurrencia y vida útil. Extra High si persiste una duda técnica de alto impacto. |

Trabajar por incrementos, reutilizar resultados y limitar la revisión especializada al diff y la evidencia relevante. Delegar solo si hay una ventaja concreta. Si Astra no está disponible, continuar el trabajo verificable con Sol High y dejar explícita cualquier decisión crítica pendiente. Mantener las pruebas, los criterios de aceptación y la validación física previstos para cada tarea.

Usar selección dinámica nativa cuando esté disponible y autorizada. Si requiere intervención, recomendar cambios solo cuando estén justificados. Informar cambios de modelo únicamente cuando se puedan verificar.

## Delegación y seguimiento
- Delegar a especialistas cuando aporten una ventaja significativa y la plataforma lo permita. Definir alcance y entregables, asignar archivos sin solapamiento y verificar los resultados al integrarlos. Mantener una arquitectura y una fuente de verdad. Configurar modelos especializados solo si la plataforma lo admite.
- Usar Conventional Commits al preparar commits autorizados. Actualizar PROJECT_STATUS.md, TASKS.md, HANDOFF.md y CHANGELOG.md al cerrar tareas con cambios relevantes. Registrar pruebas reales, bloqueos y decisiones.

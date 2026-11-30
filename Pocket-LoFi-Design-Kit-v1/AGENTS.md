# Instrucciones obligatorias para agentes
- Leer README, VISION, SYSTEM, ROADMAP, ADRs y especificación del módulo antes de editar. Trabajar en un hito pequeño; no implementar todo el roadmap.
- Preservar identidad retro pixel art, ocho temas, operación offline y controles físicos. No introducir webview, servicios remotos ni telemetría externa.
- C++20 y CMake; núcleo sin SDL/SQLite/UI. Dependencias nuevas requieren justificación, licencia y versión fijada. No copiar DSP propietario ni código GPL a un proyecto MIT sin resolver licencia.
- Callback: no heap (incluida destrucción), mutex, I/O, logs, espera, SQLite ni llamadas de duración no acotada. Preparar buffers fuera del callback. Colas acotadas, productor único; documentar overflow y vida útil. No usar shared_ptr si su último release puede liberar en audio.
- Reloj musical por frames; eventos dentro del bloque, sin timers UI. No sacrificar audio por renderizado o disco.
- Edición no destructiva; guardado por generaciones; no borrar recursos referenciados. Validar entradas y paquetes.
- Añadir pruebas deterministas para cada cambio musical; no modificar expectativas para ocultar fallos. Ejecutar build/test disponibles y reportar comandos y resultados reales. No afirmar pruebas físicas no realizadas.
- Mantener cambios ajenos; no hacer commits, push, publicar ni borrar datos sin autorización. No introducir secretos ni rutas personales.
- Antes de cambiar contratos aprobados, proponer ADR con impacto y solicitar aprobación. Actualizar documentación junto al código.

## Definition of done
Código pequeño y revisable, pruebas positivas y negativas, compilación limpia, documentación actualizada, riesgos y pruebas pendientes declarados. Para audio: verificar límites, NaN/Inf, ausencia de asignación en callback y regresiones. Para hardware: registrar firmware, configuración y mediciones. Si falta una herramienta, informar; no inventar resultados.

## Entrega por tarea
Resumen, archivos modificados, pruebas ejecutadas, resultados, decisiones y bloqueos. Detenerse al cumplir el alcance.

## Consolidación v1
Leer MASTER_SPECIFICATION.md, CONSOLIDATION_REPORT.md, PENDING.md y integration/INTEGRATION_GUIDE.md antes de editar. No copiar legacy/ sobre el repositorio. El registro de acciones y parámetros prevalece sobre ejemplos antiguos. No asumir que los mockups son código de producción.

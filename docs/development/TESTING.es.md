# Estrategia de calidad

*[English](TESTING.md) · Español*

Catch2/CTest candidatos; unit tests headless, integración WAV/JSON, golden audio con tolerancia numérica, señales sintéticas, seed fija. Sanitizers ASan/UBSan y TSan en ejecuciones separadas; no usar sus tiempos como benchmark. Probar callback con contador de allocations y estrés de colas. CI Windows/macOS/Linux; ARM cuando sysroot esté fijado. No publicar release por CI solamente.

Registro hardware: fecha, firmware, ABI, build commit, backend, formato negociado, buffer, voces, FX, duración, p50/p99/max, misses, RSS, temperatura si disponible, latencia medida y método. Objetivo p99 <50% bloque, cero misses en escenario de 30 min; si falla, investigar y revisar presupuesto. Pruebas de recuperación con copias descartables, nunca datos reales únicos.

Definition of done en AGENTS.md. Aceptación final: importar, chop, tocar, grabar, groove, FX, mezclar, resample, guardar, reiniciar, recuperar y exportar beat en consola.

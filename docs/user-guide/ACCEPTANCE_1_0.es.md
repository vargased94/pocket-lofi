# Aceptación 1.0 en la consola

*[English](ACCEPTANCE_1_0.md) · Español*

La 0.9 está completa en escritorio. La 1.0 se acepta en la RG35XX Pro con muOS, con el zip de `build/portmaster/pocketlofi.zip` (instalación en `packaging/portmaster/README.md`). Anotar en cada punto: resultado (sí/no), observaciones y, si aplica, `log.txt`.

## Arranque y hardware (S0-01, S0-04, S0-07)

1. La app arranca desde Ports y `log.txt` registra firmware, kernel, glibc, `AUDIO … Hz … f` y resolución.
2. Pantalla a 640 × 480, sin parpadeo ni recorte.
3. Cada botón responde según el manual: Y X B A, L1 L2 R1 R2, cruceta, Select, Start y Menu. Anotar cualquier diferencia de mapeo.
4. Menu vuelve atrás y cierra desde Perform.

## Audio y rendimiento (S0-08)

5. Un patrón de 4 compases con 16 pads sonando durante 30 minutos, con VINYL, DELAY, VERB y MIX activos: sin cortes ni crujidos. Si cruje, probar `AUDIO_FRAMES` a 512 (el lanzador usa 256 con el gobernador `performance`) y anotar el valor que queda estable.
6. Medir el render con `ports/pocketlofi/tools/perf-bench.aarch64 128 10` por SSH (repetir con 256 y 512). Criterio: p99 por debajo del 50 % del plazo del bloque elegido.
7. Latencia: grabar unos golpes con REC y comparar con la cuadrícula. Si hay retraso, ajustar REC OFFSET en SETTINGS hasta que caigan en su sitio y anotar el valor.

## Flujo musical completo

8. Asignar WAV a pads, recortar en Chop con PRF VINTAGE y tocar los recortes.
9. Programar dos patrones, encadenarlos en SONG y aplicar GROOVE HEAVY.
10. Grabar en vivo con REC sobre el transporte.
11. FX: cargar el preset DUSTY SOUL; mantener X con DJFX STUT 1/16 sobre el beat.
12. MIX: bajar hats, panear, cortar graves de acordes y enviar los pads de batería al bus A con DRIVE.
13. Resample: grabar 4 s del master en RECORD y tocarlo desde el pad.
14. Exportar el beat con R1 en Projects; copiar el WAV a un ordenador y escucharlo. Comparar sus LUFS con los del mensaje.

## Almacenamiento

15. Guardar el kit, apagar la consola, encender y abrirlo: suena igual, con FX y mezcla.
16. Empaquetar el kit (L1), copiar el `.plkit` a `imports/` de otra instalación (o a la misma), importarlo y abrirlo.
17. Recuperación: editar, esperar más de 30 s, cerrar la app sin guardar y abrir el AUTOSAVE más reciente.
18. Anotar el tiempo de guardado de kits grandes en la SD.

## Cierre

19. Todos los puntos en «sí» → 1.0 aceptada. Registrar resultados en `PROJECT_STATUS.md` (S0-01, S0-04, S0-07, S0-08) y cerrar los gates de los hitos.

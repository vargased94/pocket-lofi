# Hybrid Storage
Raíz configurable PocketLoFi/{projects,samples,presets,themes,exports,imports,backups,recovery,cache,database,config}. Portable por defecto inicialmente; Linked referencia librería; Hybrid recopila al compartir. IDs estables y hash de contenido; rutas relativas validadas. WAV originales inmutables. SQLite índice reconstruible; tags/favoritos persistentes también fuera del índice. Worker realiza I/O, análisis y decodificación.

Proyecto: project.json, pads.json, patterns.json, arrangement.json, mixer.json, effects.json, scenes.json, samples/, snapshots/, recovery/, cache/. Generaciones completas: escribir temporal en mismo filesystem, validar, fsync archivos y directorios cuando soporte, publicar manifiesto por rename, conservar anterior. Comprobar semántica real FAT/exFAT/Linux; no prometer atomicidad ante fallo físico. Autosave 30s si dirty, cinco generaciones propuestas; snapshots referencian assets inmutables; no GC de assets referenciados. Disco lleno conserva última generación válida. Migraciones versionadas, backup previo, rechazar versión futura sin sobrescribir.

Browser: carpetas, categorías, favoritos, recientes, packs, proyecto, grabaciones, búsqueda. Preview aislado. WAV inicial; AIFF/FLAC/MP3/OGG/AAC posteriores. BPM/key estimados editables, waveform cache regenerable. Streaming largo posterior; precargar antes de disparar.

.plf ZIP abierto con manifest, proyecto, samples, presets, licenses, preview opcional. .plkit/.plpack/.plfx/.plgroove/.pltheme/.plmix/.plprofile propuestas. Validar rutas absolutas, traversal, symlinks, tamaño descomprimido, cantidad de entradas, colisiones y hashes; extraer en staging. No incluir material sin derechos. Companion React/Tauri futuro, no dependencia.

Pruebas: roundtrip, fallos inyectados en cada fase, disco lleno, WAV corrupto, assets faltantes, migración, rebuild, ZIP malicioso, snapshots, audio concurrente sin glitches.

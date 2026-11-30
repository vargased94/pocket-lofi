# Especificación maestra v1
Estado: diseño aprobado; implementación y hardware no verificados.
Pocket Lo-Fi: sampler/groovebox offline, open source MIT propuesto. C++20, CMake, SDL2; Windows 11 principal, macOS secundario, muOS ARM64 objetivo. Monolito modular: presentación, aplicación, núcleo musical, infraestructura y plataforma. Núcleo sin SDL/SQLite. 48 kHz estéreo float32, 64 pads en 4 bancos, 32 voces Balanced, 16 patrones de 1–4 compases, 960 PPQN, 30–300 BPM, 4/4. 24 tipos FX, 8 slots + limitador. 16 choke groups + OFF. Pitch ±24 semitonos. UI 320×240 lógica, 640×480 física, nearest 2x, ocho temas, bitmap, 4px grid. Amber predeterminado.
## Autoridad
Este documento y CONSOLIDATION_REPORT prevalecen sobre legacy y ADR históricos. Contratos de dominio: registros JSON, schemas y docs nuevos. Mockups reconstruidos V3 son referencias visuales provisionales, no código ejecutable musical. Roadmap determina alcance, no todos los sistemas a la vez.
## Audio
Playback → envelope/input gain → sound profile → gain/pan/mute/solo → Dry o A/B/C (2 FX seriales) → suma → master 2 FX → gain → limiter −1 dBFS sample peak → salida/captura/export. Preview independiente. Headroom −6 a −3 dBFS. Audio callback sin heap, locks, IO, logs, espera o destrucción costosa. Dispatcher único productor SPSC; MIDI/IO agregados fuera de RT. Overflow debe preservar releases o panic. Buffers inmutables, liberación fuera de RT. Reloj uint64 frames; eventos intrabloque.
## Rendimiento
Eco 16 voces/1024/30fps/lineal; Balanced 32/512/60/Hermite; Studio experimental 64/256/60/interpolación avanzada pendiente. 128 frames solo pruebas. Pool inicial 256 MiB, no cargar biblioteca completa. p99 callback <50% bloque, 60 min sin underruns, latencia física objetivo <20ms no medida. Sin cambios silenciosos de calidad ni gobernadores.
## Contenido objetivo
512 samples únicos, 16 kits, 128 patrones, 32 grooves, 128 recursos FX incluyendo racks/cadenas. Desarrollo 16/1/4/2/8; Alpha 64/2/16/8/32; Beta 256/8/64/16/64. No confundir objetivos con inventario.
## Plataforma
RG35XX Pro, muOS 2606.0 ANDROMEDA db2a3bd0, Linux 4.9.170, aarch64, Cortex-A53 4 núcleos hasta 1.8GHz reportados, Mali-G31, RAM reportada 973.35MB. TF1 sistema/app, TF2 datos, dos Kingston 64GB nominales. ABI, montajes, USB Audio/MIDI, SDL y PortMaster pendientes de prueba. Sin rutas rígidas ni modificaciones de firmware.
## Referencias físicas
PO-33 K.O! y EP-133 K.O. II actuales; SP-404 MKII futuro. No clonar DSP propietario.

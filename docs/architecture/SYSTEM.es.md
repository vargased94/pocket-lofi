# Hybrid Modular Architecture

*[English](SYSTEM.md) · Español*

Monolito modular. apps/pocket-lofi compone src/{core,application,audio,sampler,sequencer,profiles,dsp,mixer,resampling,storage,library,input,platform,ui}. tests, benchmarks, assets, config, cmake/toolchains, packaging/portmaster. Crear archivos cuando tengan responsabilidad real.

```mermaid
graph TD
App --> UI
App --> Input
App --> Audio
App --> Storage
App --> Library
App --> Platform
Audio --> Sequencer
Audio --> Sampler
Audio --> Mixer
Audio --> Resampling
Sampler --> Profiles
Mixer --> DSP
Sequencer --> Core
Sampler --> Core
DSP --> Core
Storage --> Core
Platform --> SDL2
```

Estado persistente editable (main), estado runtime (audio), estado visual (main). Worker decodifica, guarda, indexa y analiza; nunca modifica runtime directamente. Main es productor único de comandos SPSC hacia audio; retorno por cola separada. Preparar snapshots inmutables y publicar handles con generación; audio confirma retiro, worker libera. No destruir buffers en callback. Colas llenas: coalescer parámetros continuos fuera de audio, rechazar explícitamente operaciones no críticas, reservar capacidad para releases/stop y mecanismo de panic acotado. Nunca perder silenciosamente note-off. Telemetría descartable con contador. Definir capacidad mediante pruebas de estrés.

AudioCommand: tipo, target, parámetro, valor, targetFrame, identificador de trigger/generación cuando aplique. Eventos tardíos se aplican al primer frame disponible y se contabilizan. Orden estable por frame y prioridad documentada; release/choke antes de nuevo trigger cuando coincidan. Transporte separado del reloj monotónico de audio. Cambios de proyecto preparados fuera del callback, intercambio seguro con fade y confirmación.

Objetivo 48 kHz float32 estéreo, 512 frames (10.667 ms), probar 256. Negociar formato real; adaptar backend fuera del núcleo. 32 voces, 64 pads, 3 buses ×2 slots y 2 master slots como propuesta. p99 callback <50% del bloque; cero deadlines perdidos en prueba representativa de 30 min. Medir latencia física, no confundir con tamaño de bloque. UI 320×240 lógica, 640×480 física objetivo, nearest neighbor, 60 FPS. Eco 16 voces/1024/30 FPS; Balanced 32/512/60; Studio 64/256/60 desktop. No cambiar calidad durante captura sin autorización.

Memoria: audio estéreo float32 48k = 384000 bytes/s; 320s =117.19 MiB; skipback 30s=10.99 MiB. Presupuestos preliminares DSP24, UI12, estado8, caché16, reserva24 MiB; medir RSS y picos de carga, limitar pool según RAM libre real. Sin garantía de hardware.

Stack candidato: C++20, SDL2, ALSA alternativo, CMake, Catch2/CTest, dr_wav, nlohmann/json, SQLite, miniz, xxHash/SHA256, Signalsmith Stretch. Versiones/licencias pendientes. CI desktop Windows/macOS/Linux, sanitizers, ARM con sysroot comprobado. PortMaster objetivo, no compatibilidad certificada.

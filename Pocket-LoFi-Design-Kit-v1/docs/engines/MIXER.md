# Hybrid Mixer y resampling
Voz → perfil → canal de pad (64 lógicos) → dry o buses A/B/C → suma estéreo → master DSP → gain/limiter → salida. Dos slots por bus y master propuestos. Aux returns posteriores; prohibir ciclos en grafo inicial. Pan de potencia constante como candidato, gain dB a lineal, headroom interno float. Mute/solo y parámetros suavizados; medidores peak/RMS fuera de ruta crítica. Definir política solo/mute y taps pre/post explícitos antes de implementar.

Captura desde pad, bus o master, ring buffer acotado, escritura WAV por worker. Overflow: detener captura y notificar, nunca bloquear audio. Preview independiente, excluido de export/resample por defecto. Export offline mediante mismo motor con estado aislado, semilla y duración/tails definidos; no avanzar transporte activo. Skip-back 30s objetivo posterior; USB audio/MIDI dependen de hardware.

Pruebas: suma, pan, mute/solo, rutas, bypass, clipping, taps exactos, export determinista, overflow y aislamiento preview.

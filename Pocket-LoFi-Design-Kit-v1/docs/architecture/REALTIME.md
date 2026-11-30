# REALTIME

Dispatcher único SPSC, colas acotadas, timestamps targetFrame, comandos POD. UI editable vs Runtime preparado. Preparar swaps fuera de RT; liberar recursos fuera del callback. Voice steal libre→release→quiet→old con fade. Workers IO/análisis. Captura y MIDI con colas independientes. No usar shared_ptr si último release destruye en RT.

# DEPLOYMENT SYSTEM

TF1 app/OS, TF2 datos. ApplicationRoot/UserDataRoot configurables, no rutas rígidas. PortMaster y manual offline; verificar ABI glibc/libstdc++ SDL ALSA y mounts. Stage update, hash, validate, switch version, rollback; no tocar proyectos. Migración copia previa. Sin autoformat, root o kernel changes. Paquete bin/lib/assets/config/VERSION/LICENSES manifest/checksums, launcher condicionado a requisitos reales.

#!/bin/sh
for cmd in "uname -a" "uname -m" "cat /proc/meminfo" "cat /proc/mounts" "getconf GNU_LIBC_VERSION" "cat /proc/asound/cards" "cat /proc/asound/pcm" "aplay -l" "arecord -l" "lsusb" "lsmod" "aconnect -l" "amidi -l" "df -h"; do
 printf "\n--- %s ---\n" "$cmd"
 sh -c "$cmd" 2>&1 || true
done

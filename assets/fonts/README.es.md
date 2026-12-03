# Tipografía de Perform

*[English](README.md) · Español*

Atlas de cobertura de DejaVu Sans Mono Book 2.37. Se usa para reproducir el peso, la métrica y el suavizado del mockup del Design Kit a 320 × 240. El atlas está incorporado en el binario. SDL lo dibuja con escala entera, sin requerir fuentes del sistema, Cairo ni FreeType al ejecutar.

Fuente oficial [DejaVu Fonts 2.37](https://github.com/dejavu-fonts/dejavu-fonts/releases/tag/version_2_37). SHA-256 del archivo tar.bz2 oficial: `fa9ca4d13871dd122f61258a80d01751d603b4d3ee14095d65453b4e846e17d7`. Consulta [la licencia incluida](DejaVu-LICENSE.txt).

Para regenerar el atlas, compilar `tools/generate_perform_font.c` con los encabezados y bibliotecas de Cairo y FreeType. Ejecutarlo con `DejaVuSansMono.ttf` del paquete oficial y guardar stdout en `src/ui/perform_font_data.hpp`. Cairo usa hinting ligero, métricas ajustadas a píxel y cobertura de grises. El atlas genera glifos de 12–20 px directamente para la salida de 640 × 480.

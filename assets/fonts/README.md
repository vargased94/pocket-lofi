# Perform typography
*English · [Español](README.es.md)*

Coverage atlas of DejaVu Sans Mono Book 2.37. It is used to reproduce the weight, metrics and anti-aliasing of the Design Kit mockup at 320 × 240. The atlas is embedded in the binary. SDL draws it with integer scaling, without requiring system fonts, Cairo or FreeType at runtime.

Official source: [DejaVu Fonts 2.37](https://github.com/dejavu-fonts/dejavu-fonts/releases/tag/version_2_37). SHA-256 of the official tar.bz2 file: `fa9ca4d13871dd122f61258a80d01751d603b4d3ee14095d65453b4e846e17d7`. See [the included license](DejaVu-LICENSE.txt).

To regenerate the atlas, compile `tools/generate_perform_font.c` with the Cairo and FreeType headers and libraries. Run it with `DejaVuSansMono.ttf` from the official package and save stdout to `src/ui/perform_font_data.hpp`. Cairo uses light hinting, pixel-aligned metrics and grayscale coverage. The atlas generates 12–20 px glyphs directly for the 640 × 480 output.

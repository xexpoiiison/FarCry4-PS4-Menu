# Fonts

The in-game menu draws its text with glyphs rasterised from **Roboto** (Regular,
Medium and Bold Condensed) by Christian Robertson, licensed under the Apache License,
Version 2.0: https://www.apache.org/licenses/LICENSE-2.0

`src/render/font_data.c` is generated from the TTF files with:

    python tools/make_font.py Roboto-Regular.ttf Roboto-Medium.ttf Roboto-BoldCondensed.ttf

The script needs no packages. It flattens the glyph outlines, rasterises them
with anti-aliasing (exact horizontal coverage, 8 vertical samples per pixel)
and stores each glyph as rectangles of equal coverage, which the HUD backend
draws as quads with matching alpha.

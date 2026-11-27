#include "font.h"

const FontFace *font_face(int face)
{
    if (face < 0 || face >= FONT_FACES)
        face = FONT_BODY;
    return &k_font_faces[face];
}

const FontGlyph *font_glyph_of(const FontFace *face, char c)
{
    unsigned char code = (unsigned char)c;
    if (code < FONT_FIRST || code > FONT_LAST)
        code = '?';
    return &face->glyphs[code - FONT_FIRST];
}

float font_text_width(int face_id, const char *text, float height)
{
    if (!text)
        return 0.0f;
    const FontFace *face = font_face(face_id);
    float scale = height / (float)face->line_height;
    float width = 0.0f;
    for (const char *c = text; *c; c++)
        width += font_glyph_of(face, *c)->advance / 16.0f;
    return width * scale;
}

float font_text_width_tracked(int face, const char *text, float height, float tracking)
{
    float width = font_text_width(face, text, height);
    int length = 0;
    for (const char *c = text; c && *c; c++)
        length++;
    return length > 1 ? width + tracking * (float)(length - 1) : width;
}

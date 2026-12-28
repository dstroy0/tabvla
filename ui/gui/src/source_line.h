// tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
// SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
// source_line.h: one line of a text of the document store, drawn in the colors of its grammar. A cell of a notebook and
// the form of a new plugin draw their lines with it (source_line.c)
#ifndef GUI_SOURCE_LINE_H
#define GUI_SOURCE_LINE_H
#include "window/glyphs.h"
#include "window/palette.h"

typedef struct SourceLineCfg SourceLineCfg;

// The line `line` of the text under `key`, `length` bytes at `text`, drawn from `x` with its baseline centered in
// `rect`. `size` is the size of its characters in pixels of the raster. Each run of the line has the color of its name,
// and a line with no runs yet has the color of the editor's text. The draw stays inside `clip`
void source_line_draw(const SourceLineCfg *args);
// The bytes of the first `units` UTF-16 units of `length` bytes of `text`. A character past U+FFFF takes two units
unsigned long long source_line_units_bytes(const SourceLineCfg *args);

struct SourceLineCfg
{
    Raster *raster;
    const Palette *palette;
    const char *key;
    unsigned long long line;
    const char *text;
    unsigned long long length;
    unsigned long long units;
    unsigned int size;
    float x;
    Rect rect;
    Rect clip;
};

typedef struct
{
    void (*draw)(const SourceLineCfg *args);
    unsigned long long (*units_bytes)(const SourceLineCfg *args);
} SourceLineNs;
EMBED_TABLE_LAYOUT(SourceLineNs, draw, units_bytes);
EMBED_TABLE_STORAGE SourceLineNs source_line EMBED_UNUSED = {
    .draw = source_line_draw,
    .units_bytes = source_line_units_bytes,
};

#endif

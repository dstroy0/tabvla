// tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
// SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
// program_icon.h: the icon of tabvla, drawn at any size. It is a dark tile with a line inside its edge, and four panes
// of glass on the tile. The panes have the places of the parts of the window: the bar, the side, the editor and the
// status bar. The window shows the glass by itself on its own ground (program_icon.c)
#ifndef GUI_PROGRAM_ICON_H
#define GUI_PROGRAM_ICON_H
#include "embed_dispatch_layout.h"
#include "graphics/raster/raster.h"

typedef struct ProgramIconCfg ProgramIconCfg;

// The icon drawn into `pixels`, `size` by `size` of them, row after row from the top. Each pixel is its straight color
// with its alpha, and a pixel outside the tile is clear. The cover of each part lies in the work part for icons of the
// window's block for the time of the call. The answer is 1, or 0 where there is no size or the block gives no span.
//
// Then the same call for the glass with no tile and no line. The panes fill the square, with the light round them, and
// the gaps between them are clear
int program_icon_draw(const ProgramIconCfg *args);
int program_icon_glass(const ProgramIconCfg *args);

struct ProgramIconCfg
{
    Color *pixels;
    unsigned int size;
};

typedef struct
{
    int (*draw)(const ProgramIconCfg *args);
    int (*glass)(const ProgramIconCfg *args);
} ProgramIconNs;
EMBED_TABLE_LAYOUT(ProgramIconNs, draw, glass);
EMBED_TABLE_STORAGE ProgramIconNs gui_program_icon EMBED_UNUSED = {
    .draw = program_icon_draw,
    .glass = program_icon_glass,
};

#endif

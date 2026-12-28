// tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
// SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
// icon_file.c: the write of the icon files of tab and imp. The writer of the run puts them into the folder it runs in.
// The file tabvla.ico has the icon that the window of tab draws (program_icon.h). The file impero.ico has the picture
// impero.png at a smaller size. Each has every size at which the system shows an icon (formats/ico/ico_write.h)
#include "../../../../../ui/gui/src/program_icon.h"
#include "file_defs/qry/writer/qry_member.h"
#include "formats/ico/ico_write.h"
#include "formats/png/png.h"
#include "platform/platform.h"
#include "text/reply.h"
#include "window/block.h"
#include "window/pages.h"

// the sizes the file has, the system's own from the list's smallest to the largest it shows
static const unsigned int s_sizes[] = {16u, 24u, 32u, 48u, 64u, 128u, 256u};
#define ICON_SIZES (EMBED_SIZEOF(s_sizes) / EMBED_SIZEOF(s_sizes[0]))
// the picture of impero from the folder that the program runs in, build/gui_test of the tree
#define ICON_IMPERO "../../ui/cli/icon/impero.png"

// the pixels of one icon, at the largest side
static Color s_pixels[ICO_WRITE_SIDE * ICO_WRITE_SIDE];

static void put_line(const char *name, const char *text)
{
    VerbaLinea *const output_line = platform_line_out();
    mmgr_line_put(output_line, name);
    mmgr_line_put(output_line, text);
    mmgr_line_ch(output_line, '\n');
    platform_line_out_ended();
}

// the icon of tabvla at `size`, as its window draws it
static int tabvla_drawn(unsigned int size, Color *pixels)
{
    return EMBED_CALL(gui_program_icon.draw, ProgramIconCfg, .pixels = pixels, .size = size);
}

// The picture of impero at `size`. Each pixel is the mean of the pixels of the picture that lie on it
static int impero_drawn(unsigned int size, Color *pixels)
{
    Reply mapped = {EMBED_NULL, 0ULL};
    if (!EMBED_CALL(reply_path.read, ReplyPathCfg, .path = ICON_IMPERO, .reply_out = &mapped))
    {
        return 0;
    }
    Raster icon = {.width = size, .height = size, .pixels = pixels};
    // the bytes of a file are the bytes of the PNG
    const unsigned int answer =
        EMBED_CALL(formats_png.read, PngCfg, .bytes = (const unsigned char *)(const void *)mapped.text,
                   .size = mapped.size, .raster = &icon, .capacity = (unsigned long long)size * size, .width_max = size,
                   .height_max = size, .owner = g_view_owner);
    EMBED_CALL(reply_path.let_go, ReplyPathCfg, .path = ICON_IMPERO, .reply_out = &mapped);
    return (answer == PNG_READ) && (icon.width == size) && (icon.height == size);
}

// The icon that `drawn` draws written as the file `name`: 1, or 0 with the reason put. The file goes in one cell of the
// temporary tier at the count of its bytes. The writer of the run then takes the file whole
static int file_written(const char *name, IcoWriteDrawn *drawn)
{
    const IcoWriteCfg sizes = {.sizes = s_sizes, .count = (unsigned int)ICON_SIZES};
    const unsigned long long count = formats_ico_write.bound(&sizes);
    char *const cell = (char *)platform_cell_taken(count, platform_place_g_program_owner, PLATFORM_TIER_TEMPORARY);
    if (cell == EMBED_NULL)
    {
        put_line(name, " could not be written");
        return 0;
    }
    unsigned long long size = 0ULL;
    // Explicit cast takes the cell as bytes with no sign
    const unsigned int answer =
        EMBED_CALL(formats_ico_write.written, IcoWriteCfg, .sizes = s_sizes, .count = (unsigned int)ICON_SIZES,
                   .drawn = drawn, .pixels = s_pixels, .out = (unsigned char *)cell, .room = count, .size_out = &size);
    const int written = (answer == ICO_WRITTEN) && (qry_member_written(name, cell, size) != 0ULL);
    platform_cell_released(cell, platform_place_g_program_owner);
    put_line(name, written ? " written, 16 to 256"
                           : ((answer == ICO_WRITE_UNDRAWN) ? " was not drawn" : " could not be written"));
    return written;
}

int program_main(int word_count, char **words)
{
    (void)word_count;
    (void)words;
    (void)pool_made(POOL_BYTES);
    // the icon of tabvla takes its work from the block of the window of tab
    if (!EMBED_CALL(window_block_size.init, BlockSizeCfg, .pages = window_block_pages(), .width = 1440u,
                    .height = 920u))
    {
        put_line("icon_file: ", "the block of the window is not there");
        return 1;
    }
    const int tabvla = file_written("tabvla.ico", tabvla_drawn);
    const int impero = file_written("impero.ico", impero_drawn);
    EMBED_CALL(window_block_size.free, BlockSizeCfg);
    return (tabvla && impero) ? 0 : 1;
}

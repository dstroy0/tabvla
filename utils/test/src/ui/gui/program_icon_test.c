// tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
// SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
// program_icon_test.c: the check of the icon of tabvla. The tile is opaque and its corners are clear. Each pane has its
// own color, from blue at the bottom left to a pale blue at the top right. The gaps between the panes are dark. The
// icon has the same parts at each size that a system shows. The glass by itself has no tile: its corners and its gaps
// are clear
#include "../../../../../ui/gui/src/program_icon.h"
#include "../cli/cli_check.h"
#include "window/block.h"
#include "window/pages.h"

#define ICON_TEST_LARGE 256u
// the side of the tile in the units of the icon, and where the tile starts
#define ICON_TEST_UNITS 824u
#define ICON_TEST_START 100u

static Color s_pixels[ICON_TEST_LARGE * ICON_TEST_LARGE];

// The pixel of the icon of `size` at the place x, y in units.
static Color at(unsigned int size, unsigned int x, unsigned int y)
{
    const unsigned int column = ((x - ICON_TEST_START) * size) / ICON_TEST_UNITS;
    const unsigned int row = ((y - ICON_TEST_START) * size) / ICON_TEST_UNITS;
    return s_pixels[(row * size) + column];
}

// how bright a pixel is, as the sum of its three colors
static unsigned int light(Color color)
{
    return RED_OF(color) + GREEN_OF(color) + BLUE_OF(color);
}

int program_main(int word_count, char **words)
{
    (void)word_count;
    (void)words;
    (void)pool_made(POOL_BYTES);
    cli_check(EMBED_CALL(window_block_size.init, BlockSizeCfg, .pages = window_block_pages(),
                         .width = CLI_CHECK_MONITOR_WIDTH, .height = CLI_CHECK_MONITOR_HEIGHT),
              "the block is reserved for the monitor");
    cli_check(!EMBED_CALL(gui_program_icon.draw, ProgramIconCfg, .pixels = s_pixels, .size = 0u),
              "an icon with no size is not drawn");
    static const unsigned int s_sizes[] = {16u, 24u, 32u, 48u, 64u, 128u, 256u};
    for (unsigned int each = 0u; each < (EMBED_SIZEOF(s_sizes) / EMBED_SIZEOF(s_sizes[0])); each += 1u)
    {
        const unsigned int size = s_sizes[each];
        cli_check(EMBED_CALL(gui_program_icon.draw, ProgramIconCfg, .pixels = s_pixels, .size = size),
                  "the icon is drawn at a size of the system");
        cli_check((ALPHA_OF(s_pixels[0]) < 16u) && (ALPHA_OF(s_pixels[(size * size) - 1u]) < 16u) &&
                      (ALPHA_OF(s_pixels[size - 1u]) < 16u) && (ALPHA_OF(s_pixels[size * (size - 1u)]) < 16u),
                  "the corners outside the tile are clear");
        cli_check((ALPHA_OF(at(size, 512u, 512u)) == 255u) && (ALPHA_OF(at(size, 512u, 180u)) == 255u),
                  "the tile is opaque");
        const Color low = at(size, 300u, 715u);
        const Color high = at(size, 730u, 420u);
        const Color ground = at(size, 200u, 512u);
        cli_check((BLUE_OF(low) > 150u) && (BLUE_OF(low) > RED_OF(low) + 90u), "the bottom left of the glass is blue");
        cli_check((RED_OF(high) > 170u) && (GREEN_OF(high) > 190u) && (BLUE_OF(high) > 200u),
                  "the top right of the glass is pale");
        cli_check((light(ground) < 160u) && (light(low) > light(ground)), "the tile round the glass is dark");
    }
    // the last size drawn is the largest, where each gap has pixels of its own
    cli_check((light(at(ICON_TEST_LARGE, 600u, 361u)) < 200u) && (light(at(ICON_TEST_LARGE, 396u, 500u)) < 200u) &&
                  (light(at(ICON_TEST_LARGE, 600u, 663u)) < 200u),
              "the gaps between the panes are dark");
    cli_check(light(at(ICON_TEST_LARGE, 320u, 450u)) > 200u, "the pane of the side is there");
    // the glass by itself fills its square
    cli_check(!EMBED_CALL(gui_program_icon.glass, ProgramIconCfg, .pixels = s_pixels, .size = 0u),
              "the glass with no size is not drawn");
    cli_check(EMBED_CALL(gui_program_icon.glass, ProgramIconCfg, .pixels = s_pixels, .size = ICON_TEST_LARGE),
              "the glass is drawn by itself");
    const Color *const middle = &s_pixels[(ICON_TEST_LARGE / 2u) * ICON_TEST_LARGE];
    cli_check((ALPHA_OF(s_pixels[0]) < 32u) && (ALPHA_OF(s_pixels[(ICON_TEST_LARGE * ICON_TEST_LARGE) - 1u]) < 32u),
              "the corners of the glass by itself are clear");
    cli_check((ALPHA_OF(middle[40]) == 255u) && (ALPHA_OF(middle[160]) == 255u), "its panes are opaque");
    // the gap between the side and the editor is at 396 of the units, which start at 232 and have 560 to the square
    cli_check(ALPHA_OF(middle[((396u - 232u) * ICON_TEST_LARGE) / 560u]) < 32u, "the gap between its panes is clear");
    EMBED_CALL(window_block_size.free, BlockSizeCfg);
    return cli_on_check();
}

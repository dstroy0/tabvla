// tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
// SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
// wordmark_test.c: the wordmark's check. The wordmark starts with no icon home, and the icon then lands home. The
// wordmark tells that it read the tree. The icon's square in the bar has a size once the icon is home, and the icon
// draws on it. TABVLA's way down and its opacity stay in their ranges
#include "../../../../../ui/gui/src/gui_icons.h"
#include "../../../../../ui/gui/src/wordmark.h"
#include "../cli/cli_check.h"
#include "window/block.h"
#include "window/frame.h"
#include "window/icons.h"
#include "window/palette.h"

int program_main(int word_count, char **words)
{
    (void)word_count;
    (void)words;
    (void)pool_made(POOL_BYTES);
    EMBED_CALL(wordmark_still_table.colors, WordmarkStillCfg);
    cli_check(EMBED_CALL(window_block_size.init, BlockSizeCfg, .pages = window_block_pages(),
                         .width = CLI_CHECK_MONITOR_WIDTH, .height = CLI_CHECK_MONITOR_HEIGHT),
              "the block is reserved for the monitor");
    char error_text[1024];
    VerbaLinea why = {error_text, EMBED_SIZEOF(error_text), 0ULL};
    if (!EMBED_CALL(window_glyphs.init, GlyphsCfg, .faces = window_glyph_faces(), .err_msg = &why))
    {
        (void)mmgr_line_finish(&why);
        cli_check(0, error_text);
        return cli_on_check();
    }
    const Palette *const palette = EMBED_CALL(palette_scheme.palette, PaletteCfg, .scheme = SCHEME_DARK);
    WindowFrame frame = {0};
    EMBED_CALL(frame_scale.layout, FrameScaleCfg, .frame = &frame, .width = 1440u, .height = 920u, .scale = 100);
    EMBED_CALL(window_icons.init, IconsCfg, .shapes = gui_icons, .shapes_count = GUI_ICONS_COUNT);
    Raster raster;
    cli_check(EMBED_CALL(block_raster.init, BlockRasterCfg, .raster = &raster, .width = 1440u, .height = 920u),
              "the raster is taken");

    const Wordmark *const wordmark = EMBED_CALL(wordmark_still_table.state, WordmarkStillCfg);
    EMBED_CALL(wordmark_still_table.init, WordmarkStillCfg, .still = 0);
    cli_check(!wordmark->home && !wordmark->tree_read, "a wordmark made has no icon home and no tree read");
    int down = -1;
    unsigned int opacity = 999u;
    EMBED_CALL(wordmark_reads.under_at, WordmarkReadCfg, .now_ms = 1000ULL, .down = &down, .opacity = &opacity);
    cli_check((down >= 0) && (opacity <= 255u), "TABVLA's way down and its opacity are in their ranges");
    EMBED_CALL(wordmark_still_table.tree_read, WordmarkStillCfg, .still = 0);
    cli_check(wordmark->tree_read, "the tree read is told to the wordmark");
    EMBED_CALL(wordmark_still_table.land, WordmarkStillCfg, .still = 0);
    cli_check(wordmark->home, "the icon lands home");

    const Rect square = EMBED_CALL(wordmark_frame.logo_square, WordmarkFrameCfg, .now_ms = 1000ULL, .frame = &frame,
                                   .palette = palette, .raster = &raster);
    cli_check((square.width > 0) && (square.height > 0),
              "the icon's square in the bar has a size once the icon is home");
    EMBED_CALL(raster_rect_color.fill, RasterRectColorCfg, .raster = &raster, .rect = (Rect){0, 0, 1440, 920},
               .color = 0u);
    EMBED_CALL(wordmark_frame.logo_draw, WordmarkFrameCfg, .now_ms = 1000ULL, .frame = &frame, .palette = palette,
               .raster = &raster);
    int drawn = 0;
    for (int y = square.y; (y < square.y + square.height) && (y < 920); y += 1)
    {
        for (int x = square.x; (x < square.x + square.width) && (x < 1440); x += 1)
        {
            // the square lies inside the raster, as the loop's bounds hold it
            drawn |= raster.pixels[((unsigned int)y * raster.width) + (unsigned int)x] != 0u;
        }
    }
    cli_check(drawn, "the icon is drawn on its square");

    // the clock of the name starts as its first frame is on the screen, and not before
    EMBED_CALL(wordmark_still_table.init, WordmarkStillCfg, .still = 0);
    EMBED_CALL(wordmark_frame.are, WordmarkFrameCfg, .now_ms = 1000ULL);
    EMBED_CALL(wordmark_still_table.tree_read, WordmarkStillCfg, .still = 0);
    cli_check(
        !EMBED_CALL(wordmark_frame.tick, WordmarkFrameCfg, .now_ms = 20000ULL, .frame = &frame, .palette = palette) &&
            wordmark->exists,
        "a name with no frame on the screen owes none and does not leave");
    cli_check(EMBED_CALL(wordmark_reads.next_deadline_ms, WordmarkReadCfg, .now_ms = 20000ULL) == 0ULL,
              "a name with no frame on the screen sets no deadline");
    EMBED_CALL(wordmark_frame.displayed, WordmarkFrameCfg, .now_ms = 20000ULL);
    EMBED_CALL(wordmark_frame.displayed, WordmarkFrameCfg, .now_ms = 20100ULL);
    cli_check(wordmark->visible_start_ms == 20000ULL, "the first frame on the screen alone starts the clock");
    cli_check(!EMBED_CALL(wordmark_reads.moving, WordmarkReadCfg, .now_ms = 20100ULL) &&
                  (EMBED_CALL(wordmark_reads.next_deadline_ms, WordmarkReadCfg, .now_ms = 20100ULL) ==
                   20000ULL + WORDMARK_FADE_IN_DELAY_MS),
              "nothing moves in the delay, and the deadline is its end");

    // the fade in: a frame for each new picture, and none for the same picture again
    const unsigned long long fades_ms = 20000ULL + WORDMARK_FADE_IN_DELAY_MS + 100ULL;
    cli_check(EMBED_CALL(wordmark_reads.moving, WordmarkReadCfg, .now_ms = fades_ms), "the fade in moves");
    cli_check(
        EMBED_CALL(wordmark_frame.tick, WordmarkFrameCfg, .now_ms = fades_ms, .frame = &frame, .palette = palette),
        "a new picture of the fade owes a frame");
    cli_check(
        !EMBED_CALL(wordmark_frame.tick, WordmarkFrameCfg, .now_ms = fades_ms, .frame = &frame, .palette = palette),
        "the same picture owes no frame");
    const unsigned long long whole_ms = 20000ULL + WORDMARK_FADE_IN_DELAY_MS + WORDMARK_FADE_IN_MS;
    cli_check(
        EMBED_CALL(wordmark_frame.tick, WordmarkFrameCfg, .now_ms = whole_ms, .frame = &frame, .palette = palette) &&
            !EMBED_CALL(wordmark_reads.moving, WordmarkReadCfg, .now_ms = whole_ms),
        "the end of the fade owes its last frame, and then nothing moves");

    // the flight: it moves until the icon is home, rests while TABVLA waits, and moves again as TABVLA fades out
    const unsigned long long leaves_ms = 20000ULL + WORDMARK_MIN_VISIBLE_MS;
    cli_check(
        EMBED_CALL(wordmark_frame.tick, WordmarkFrameCfg, .now_ms = leaves_ms, .frame = &frame, .palette = palette) &&
            !wordmark->exists && wordmark->pours,
        "the name leaves after its least time");
    const unsigned long long exit_ms = wordmark->exit_start_ms;
    cli_check(exit_ms >= leaves_ms, "the clock of the flight starts after its stages are made");
    cli_check(EMBED_CALL(wordmark_reads.moving, WordmarkReadCfg, .now_ms = exit_ms + 100ULL), "the flight moves");
    cli_check(EMBED_CALL(wordmark_frame.tick, WordmarkFrameCfg, .now_ms = exit_ms + WORDMARK_FRAME_MS, .frame = &frame,
                         .palette = palette) &&
                  !EMBED_CALL(wordmark_frame.tick, WordmarkFrameCfg, .now_ms = exit_ms + WORDMARK_FRAME_MS + 1ULL,
                              .frame = &frame, .palette = palette),
              "a stage of the flight owes one frame");
    const unsigned long long rests_ms = exit_ms + WORDMARK_FLIGHT_MS;
    cli_check(
        EMBED_CALL(wordmark_frame.tick, WordmarkFrameCfg, .now_ms = rests_ms, .frame = &frame, .palette = palette) &&
            wordmark->home,
        "the icon is home at the end of the flight");
    const unsigned long long out_ms = exit_ms + WORDMARK_SLIDE_MS + WORDMARK_FADE_OUT_DELAY_MS;
    cli_check(!EMBED_CALL(wordmark_reads.moving, WordmarkReadCfg, .now_ms = rests_ms) &&
                  (EMBED_CALL(wordmark_reads.next_deadline_ms, WordmarkReadCfg, .now_ms = rests_ms) == out_ms),
              "TABVLA rests until its fade out, and the deadline is the start of that fade");
    cli_check(EMBED_CALL(wordmark_reads.moving, WordmarkReadCfg, .now_ms = out_ms), "the fade out moves");
    cli_check(EMBED_CALL(wordmark_frame.tick, WordmarkFrameCfg, .now_ms = out_ms + WORDMARK_FADE_OUT_MS,
                         .frame = &frame, .palette = palette) &&
                  (wordmark->exit_start_ms == 0ULL) &&
                  (EMBED_CALL(wordmark_reads.next_deadline_ms, WordmarkReadCfg,
                              .now_ms = out_ms + WORDMARK_FADE_OUT_MS) == 0ULL),
              "the name owes its last frame, and sets no deadline after it");

    EMBED_CALL(wordmark_still_table.init, WordmarkStillCfg, .still = 0);
    EMBED_CALL(window_glyphs.free, GlyphsCfg);
    EMBED_CALL(window_block_size.free, BlockSizeCfg);
    return cli_on_check();
}

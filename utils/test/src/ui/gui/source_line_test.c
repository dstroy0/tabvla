// tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
// SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
// source_line_test.c: the check of a line of a stored text drawn in its colors. The bytes of a count of UTF-16 units
// follow the width of each character. Each run draws in the color of its name, and the draw stays inside its clip
#include "../../../../../ui/gui/src/source_line.h"
#include "../cli/cli_check.h"
#include "../../../../../ui/cli/src/plugins/plugins_calls.h"
#include "../../../../../ui/cli/src/editor/document_calls.h"
#include "window/block.h"

#define TEST_KEY "source_line_test"

static Raster s_raster;

static unsigned long long bytes_of(const char *text, unsigned long long units)
{
    return EMBED_CALL(source_line.units_bytes, SourceLineCfg, .text = text,
                      .length = cellul.len(&(CatenaFinitaCfg){.src = text, .cap = 64ULL}), .units = units);
}

// how many pixels of `rect` have the color `color`, with no regard to its alpha
static unsigned int colored(Rect rect, Color color)
{
    unsigned int count = 0u;
    for (int y = rect.y; y < (rect.y + rect.height); y += 1)
    {
        for (int x = rect.x; x < (rect.x + rect.width); x += 1)
        {
            // the rectangle is inside the raster
            const Color at = s_raster.pixels[((unsigned int)y * s_raster.width) + (unsigned int)x];
            count += ((at & 0x00ffffffu) == (color & 0x00ffffffu)) ? 1u : 0u;
        }
    }
    return count;
}

int program_main(int word_count, char **words)
{
    (void)word_count;
    (void)words;
    (void)pool_made(POOL_BYTES);
    cli_check((bytes_of("abc", 2ULL) == 2ULL) && (bytes_of("abc", 9ULL) == 3ULL), "a unit of ASCII is a byte");
    cli_check(bytes_of("\xC3\xA9x", 1ULL) == 2ULL, "a character of two bytes is one unit");
    cli_check(bytes_of("\xF0\x9F\x94\xA5x", 2ULL) == 4ULL, "a character past U+FFFF is two units");

    cli_check(EMBED_CALL(window_block_size.init, BlockSizeCfg, .pages = window_block_pages(),
                         .width = CLI_CHECK_MONITOR_WIDTH, .height = CLI_CHECK_MONITOR_HEIGHT),
              "the block is reserved for the monitor");
    cli_check(EMBED_CALL(block_raster.init, BlockRasterCfg, .raster = &s_raster, .width = 600u, .height = 60u),
              "the raster is taken");
    char text[ERR_MSG_MAX_LEN];
    VerbaLinea why = {text, EMBED_SIZEOF(text), 0ULL};
    cli_check(EMBED_CALL(window_glyphs.init, GlyphsCfg, .faces = window_glyph_faces(), .err_msg = &why),
              "the faces load");

    static const char s_source[] = "{\"name\": 42}";
    const unsigned long long length = EMBED_SIZEOF(s_source) - 1ULL;
    EditorShape shape = {0ULL, 0ULL};
    char grammar[NAME_MAX_LEN];
    cli_check(
        EMBED_CALL(document_text.store, DocumentTextCfg, .text = s_source, .size = length, .key = TEST_KEY,
                   .shape = &shape) &&
            EMBED_CALL(plugins_id_key.grammar_store, PluginsIdKeyCfg, .id = "json", .key = grammar, .err_msg = &why) &&
            EMBED_CALL(document_key_grammar.colored_by, DocumentKeyGrammarCfg, .key = TEST_KEY, .grammar = grammar),
        "the text is stored with its grammar");
    const unsigned long long line = 0ULL;
    (void)EMBED_CALL(document_runs.runs_walk, DocumentRunsCfg, .key = TEST_KEY, .number = &line, .count = 1ULL);

    // one token with a color of its own, and the rest in that of the editor's text
    Palette palette = *EMBED_CALL(palette_scheme.palette, PaletteCfg, .scheme = SCHEME_DARK);
    const TokenColor number = {"number", 0xFFFF0000u};
    palette.token = &number;
    palette.token_count = 1u;
    const Rect rect = {10, 10, 400, 30};
    const Color ground = 0xFF000000u;
    EMBED_CALL(raster_rect_color.fill, RasterRectColorCfg, .raster = &s_raster, .rect = (Rect){0, 0, 600, 60},
               .color = ground);
    EMBED_CALL(source_line.draw, SourceLineCfg, .raster = &s_raster, .palette = &palette, .key = TEST_KEY, .line = 0ULL,
               .text = s_source, .length = length, .size = 20u, .x = 10.0f, .rect = rect, .clip = rect);
    cli_check(colored(rect, number.color) > 5u, "the number has the color of its name");
    cli_check(colored(rect, palette.editor_text) > 20u, "a name with no color has that of the editor's text");

    EMBED_CALL(raster_rect_color.fill, RasterRectColorCfg, .raster = &s_raster, .rect = (Rect){0, 0, 600, 60},
               .color = ground);
    const Rect clip = {10, 10, 30, 30};
    EMBED_CALL(source_line.draw, SourceLineCfg, .raster = &s_raster, .palette = &palette, .key = TEST_KEY, .line = 0ULL,
               .text = s_source, .length = length, .size = 20u, .x = 10.0f, .rect = rect, .clip = clip);
    cli_check((colored(clip, ground) < 900u) && (colored((Rect){40, 0, 560, 60}, ground) == 560u * 60u),
              "the draw stays inside its clip");

    EMBED_CALL(editor_document.release, DocumentCfg, .key = TEST_KEY);
    plugins_languages_end();
    EMBED_CALL(window_glyphs.free, GlyphsCfg);
    return cli_on_check();
}

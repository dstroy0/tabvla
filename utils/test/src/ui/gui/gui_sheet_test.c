// tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
// SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
// gui_sheet_test.c: the check of the sheets drawn over the editor. Each sheet draws in the rectangle of the editor and
// nowhere else. A hit has no palette, as the window gives it none, and it finds each part where the draw put it. A
// press on the switch of a plugin turns it, and a press on the close closes the sheet. The wheel moves the rows, and
// stops at the last. The form of a new plugin draws its sample in the colors of the plugin
#include "../../../../../ui/cli/src/plugins/plugins_off.h"
#include "../../../../../ui/cli/src/sheets/sheet_plugin.h"
#include "../../../../../ui/gui/src/gui_palette.h"
#include "../../../../../ui/gui/src/gui_sheet.h"
#include "../cli/cli_check.h"
#include "base/system_calls/system_calls.h"
#include "../../../../../ui/cli/src/plugins/plugins_calls.h"
#include "window/block.h"
#include "window/glyphs.h"
#include "window/preferences_view.h"

static WindowFrame s_frame;
static Raster s_raster;
static Work s_work;
static const Palette *s_palette;

// the sheet of the command `name` opened and drawn on the ground `ground`
static void opened(const char *name, Color ground)
{
    int ran = 0;
    (void)cli_sheet_command(&(CliViewCommandsCfg){.name = name, .ran_out = &ran});
    EMBED_CALL(window_work.open, WorkCfg, .work = &s_work, .table = gui_sheet_work_table(), .frame = &s_frame);
    EMBED_CALL(raster_rect_color.fill, RasterRectColorCfg, .raster = &s_raster, .rect = (Rect){0, 0, 1440, 920},
               .color = ground);
    EMBED_CALL(window_work.draw, WorkCfg, .work_read = &s_work, .frame = &s_frame, .raster = &s_raster,
               .palette = s_palette);
}

// how many pixels outside the editor differ from `ground`
static unsigned int outside_touched(Color ground)
{
    unsigned int touched = 0u;
    for (int y = 0; y < 920; y += 1)
    {
        for (int x = 0; x < 1440; x += 1)
        {
            const int inside =
                EMBED_CALL(glass_raster_rect.rect_holds, RasterRectCfg, .rect = s_frame.editor, .x = x, .y = y);
            // the point is inside the raster
            touched += (!inside && (s_raster.pixels[((unsigned int)y * s_raster.width) + (unsigned int)x] != ground))
                           ? 1u
                           : 0u;
        }
    }
    return touched;
}

// the first point of the editor whose hit is `index`, down the columns from its left: 1 with it into `at`
static int point_of(unsigned int index, int at[2])
{
    for (int x = s_frame.editor.x; x < (s_frame.editor.x + s_frame.editor.width); x += 4)
    {
        for (int y = s_frame.editor.y; y < (s_frame.editor.y + s_frame.editor.height); y += 4)
        {
            if (EMBED_CALL(window_work.hit, WorkCfg, .work_read = &s_work, .frame = &s_frame, .x = x, .y = y) == index)
            {
                at[0] = x;
                at[1] = y;
                return 1;
            }
        }
    }
    return 0;
}

// a press at `index` of the open sheet
static void pressed(unsigned int index)
{
    (void)EMBED_CALL(window_work.press, WorkCfg, .work = &s_work, .frame = &s_frame, .index = index);
}

// the open sheet drawn again over what the raster has
static void drawn_again(void)
{
    EMBED_CALL(window_work.draw, WorkCfg, .work_read = &s_work, .frame = &s_frame, .raster = &s_raster,
               .palette = s_palette);
}

// how many pixels of the editor right of `left` have the color `color`, with no regard to the alpha
static unsigned int colored(Color color, int left)
{
    unsigned int count = 0u;
    for (int y = s_frame.editor.y; y < (s_frame.editor.y + s_frame.editor.height); y += 1)
    {
        for (int x = left; x < (s_frame.editor.x + s_frame.editor.width); x += 1)
        {
            // the point is inside the raster
            const Color at = s_raster.pixels[((unsigned int)y * s_raster.width) + (unsigned int)x];
            count += ((at & 0x00ffffffu) == (color & 0x00ffffffu)) ? 1u : 0u;
        }
    }
    return count;
}

// the token color `name` that the palette of the preview has, through the palette's own call
static Color token_of(const char *name)
{
    static PaletteOwn s_own;
    s_own.colors = gui_palette.own()->colors;
    s_own.scheme = gui_palette.own()->scheme;
    s_own.colors.token = s_own.token;
    EMBED_CALL(window_palette_own.tokens_clear, PaletteOwnCfg, .own = &s_own);
    cli_sheet_plugin_colors(window_preferences_view_token_each, &s_own);
    EMBED_CALL(window_palette_own.tokens_place, PaletteOwnCfg, .own = &s_own);
    return EMBED_CALL(palette_length.token, PaletteLengthCfg, .palette = &s_own.colors, .name_read = name,
                      .length = cellul.len(&(CatenaFinitaCfg){.src = name, .cap = NAME_MAX_LEN}));
}

// How many pixels of the preview right of `left` have the color of a keyword. The form draws half as large again, as a
// stroke of a smaller text has no pixel of its whole color
static unsigned int keywords_drawn(int left)
{
    EMBED_CALL(frame_scale.layout, FrameScaleCfg, .frame = &s_frame, .width = 1440u, .height = 920u, .scale = 150);
    drawn_again();
    const unsigned int count = colored(token_of("keyword"), left);
    EMBED_CALL(frame_scale.layout, FrameScaleCfg, .frame = &s_frame, .width = 1440u, .height = 920u, .scale = 100);
    return count;
}

// the form of a new plugin, with `text` typed in the field `at`
static void form_typed(unsigned int at, const char *text)
{
    pressed(GUI_SHEET_AT_FIELD + at);
    EMBED_CALL(window_work.text, WorkCfg, .work = &s_work, .frame = &s_frame, .text = text,
               .length = cellul.len(&(CatenaFinitaCfg){.src = text, .cap = PATH_MAX_LEN}));
}

// New Language Plugin: its parts, its preview in the colors of the plugin, and the scroll of plugin.json
static void form_checked(Color ground)
{
    int at[2] = {0, 0};
    opened("new-plugin", ground);
    cli_check(outside_touched(ground) == 0u, "New Language Plugin draws in the editor alone");
    cli_check(point_of(GUI_SHEET_AT_FIELD + CLI_SHEET_PLUGIN_QUOTES, at) && point_of(GUI_SHEET_AT_REPLACE, at),
              "a hit finds its last field and its switch");
    cli_check(!point_of(GUI_SHEET_AT_HEAD, at) && point_of(GUI_SHEET_AT_HEAD + 1u, at),
              "Create takes no press before there is a plugin to write, and Cancel does");
    form_typed(CLI_SHEET_PLUGIN_NAME, "Quill");
    form_typed(CLI_SHEET_PLUGIN_EXTENSIONS, "quill");
    const int preview = s_frame.editor.x + (s_frame.editor.width / 2);
    const unsigned int before = keywords_drawn(preview);
    form_typed(CLI_SHEET_PLUGIN_KEYWORDS, "let");
    cli_check(cli_sheet()->ready && point_of(GUI_SHEET_AT_HEAD, at),
              "with a name and an extension Create takes a press");
    cli_check((before == 0u) && (keywords_drawn(preview) != 0u),
              "the sample has the keyword in the color of the plugin, and no such color before it");
    drawn_again();
    cli_check(outside_touched(ground) == 0u, "the preview stays in the editor");
    pressed(GUI_SHEET_AT_REPLACE);
    cli_check(cli_sheet()->replace, "a press on the switch chooses to write over a plugin");
    form_typed(CLI_SHEET_PLUGIN_FROM, "python");
    drawn_again();
    cli_check(point_of(GUI_SHEET_AT_BAR, at), "a long plugin.json has its scrollbar");
    static Color s_before[1440u * 920u];
    const unsigned long long bytes = EMBED_SIZEOF(s_before);
    memor.cpy(&(MemoriaCfg){.dst = s_before, .src = s_raster.pixels, .bytes = bytes});
    (void)EMBED_CALL(window_work.wheel, WorkCfg, .work = &s_work, .frame = &s_frame, .x = preview + 40,
                     .y = s_frame.editor.y + 500, .rows = 5);
    drawn_again();
    cli_check(memor.cmp(&(MemoriaCfg){.src = s_before, .other = s_raster.pixels, .bytes = bytes}) != 0,
              "the wheel moves the text of plugin.json");
    (void)EMBED_CALL(window_work.wheel, WorkCfg, .work = &s_work, .frame = &s_frame, .x = preview + 40,
                     .y = s_frame.editor.y + 500, .rows = 100000);
    drawn_again();
    cli_check(outside_touched(ground) == 0u, "the last line of plugin.json stops the scroll");
    pressed(GUI_SHEET_AT_CLOSE);
    cli_check(cli_sheet()->kind == CLI_SHEET_NONE, "a press on the close closes the form");
}

int program_main(int word_count, char **words)
{
    (void)word_count;
    (void)words;
    (void)pool_made(POOL_BYTES);
    char home[PATH_MAX_LEN];
    cli_check_folder("gui_sheet_home", home);
    (void)EMBED_CALL(query_name_internal.environment_set, QueryNameCtx, .name = "TABVLA_HOME", .value = home);
    cli_check(EMBED_CALL(window_block_size.init, BlockSizeCfg, .pages = window_block_pages(),
                         .width = CLI_CHECK_MONITOR_WIDTH, .height = CLI_CHECK_MONITOR_HEIGHT),
              "the block is reserved for the monitor");
    s_palette = EMBED_CALL(palette_scheme.palette, PaletteCfg, .scheme = SCHEME_DARK);
    EMBED_CALL(frame_scale.layout, FrameScaleCfg, .frame = &s_frame, .width = 1440u, .height = 920u, .scale = 100);
    cli_check(EMBED_CALL(block_raster.init, BlockRasterCfg, .raster = &s_raster, .width = 1440u, .height = 920u),
              "the raster is taken");
    char text[ERR_MSG_MAX_LEN];
    VerbaLinea why = {text, EMBED_SIZEOF(text), 0ULL};
    cli_check(EMBED_CALL(window_glyphs.init, GlyphsCfg, .faces = window_glyph_faces(), .err_msg = &why),
              "the faces load");
    EMBED_CALL(window_work.init, WorkCfg, .work = &s_work);
    const Color ground = 0xFF102030u;
    int at[2] = {0, 0};

    opened("clone", ground);
    cli_check(outside_touched(ground) == 0u, "Clone Repository draws in the editor alone");
    cli_check(point_of(GUI_SHEET_AT_FIELD, at) && point_of(GUI_SHEET_AT_HEAD, at) && point_of(GUI_SHEET_AT_CLOSE, at),
              "a hit with no palette finds its field, its button and its close");
    cli_check(point_of(GUI_SHEET_AT_ELSEWHERE, at), "a hit finds the choice of another folder");
    pressed(GUI_SHEET_AT_ELSEWHERE);
    cli_check(point_of(GUI_SHEET_AT_FOLDER, at) && point_of(GUI_SHEET_AT_FIELD + 1u, at),
              "the choice of another folder shows its field and its button");

    opened("plugins", ground);
    cli_check(outside_touched(ground) == 0u, "Plugins draws in the editor alone");
    const CliSheetRow *const first = cli_sheet_row(0u);
    char id[CLI_SHEET_ID];
    (void)cellul.copy(&(CatenaFinitaCfg){.dst = id, .src = first->id, .cap = EMBED_SIZEOF(id)});
    cli_check(point_of(GUI_SHEET_AT_SWITCH, at), "a hit finds the switch of the first plugin");
    pressed(GUI_SHEET_AT_SWITCH);
    StateEntries entries = plugins_off_alloc();
    cli_check(EMBED_CALL(plugins_off_table.is, PluginsOffCfg, .entries = &entries, .id = id),
              "a press on the switch turns the plugin off");
    plugins_off_release(&entries);
    pressed(GUI_SHEET_AT_SWITCH);
    cli_check(cli_sheet_row(0u)->mark == CLI_SHEET_MARK_ON, "and a second press turns it on");

    const unsigned int last = ((cli_sheet()->count - 1u) * GUI_SHEET_ROW_CONTROLS) + GUI_SHEET_AT_SWITCH;
    cli_check(!point_of(last, at), "the last plugin is past the foot at first");
    (void)EMBED_CALL(window_work.wheel, WorkCfg, .work = &s_work, .frame = &s_frame, .x = s_frame.editor.x + 10,
                     .y = s_frame.editor.y + 300, .rows = 1000);
    cli_check(point_of(last, at), "the wheel brings the last plugin in sight, and stops there");
    cli_check(!point_of(GUI_SHEET_AT_SWITCH, at), "with the first off the top");

    EMBED_CALL(window_work.text, WorkCfg, .work = &s_work, .frame = &s_frame, .text = "octave", .length = 6ULL);
    cli_check(cli_sheet()->count == 1u, "text typed goes to the search");
    pressed(GUI_SHEET_AT_CLOSE);
    cli_check(!EMBED_CALL(window_work.is_open, WorkCfg, .work_read = &s_work) && (cli_sheet()->kind == CLI_SHEET_NONE),
              "a press on the close closes the sheet");
    (void)gui_palette.begin();
    form_checked(ground);
    plugins_languages_end();
    EMBED_CALL(window_glyphs.free, GlyphsCfg);
    return cli_on_check();
}

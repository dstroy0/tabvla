// tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
// SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
// gui_sheet_test.c: the check of the sheets drawn over the editor. Each sheet draws in the rectangle of the editor and
// nowhere else. A hit has no palette, as the window gives it none, and it finds each part where the draw put it. A
// press on the switch of a plugin turns it, and a press on the close closes the sheet. The wheel moves the rows, and
// stops at the last
#include "../../../../../ui/cli/src/plugins/plugins_off.h"
#include "../../../../../ui/cli/src/sheets/sheet.h"
#include "../../../../../ui/gui/src/gui_sheet.h"
#include "../cli/cli_check.h"
#include "base/system_calls/system_calls.h"
#include "program/plugins/plugins.h"
#include "window/block.h"
#include "window/glyphs.h"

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

int program_main(int word_count, char **words)
{
    (void)word_count;
    (void)words;
    (void)pool_made(POOL_BYTES);
    char home[PATH_MAX_LEN];
    cli_check_folder("gui_sheet_home", home);
    (void)EMBED_CALL(query_name_internal.environment_set, QueryNameCtx, .name = "ORIOR_HOME", .value = home);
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
    plugins_languages_end();
    EMBED_CALL(window_glyphs.free, GlyphsCfg);
    return cli_on_check();
}

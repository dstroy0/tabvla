// tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
// SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
// gui_file_row.c: the row of a file that has rows of its own under it. It has an arrow that shows whether they are
// open. Then come the mark, the name and the folder of the file. The count of the rows is in a pill at the right
#include "gui_file_row.h"
#include "explorer.h"

void gui_file_row_draw(const GuiPaneCfg *pane, const GuiFileRow *row)
{
    Raster *const raster = pane->raster;
    const WindowFrame *const frame = pane->frame;
    const Palette *const palette = pane->palette;
    const Rect rect = pane->rect;
    const int pad = EMBED_CALL(gui_pane_part.scaled, GuiPanePartCfg, .pane = pane, .x = TREE_ROW_PAD);
    int x = rect.x + pad;
    const int twisty = EMBED_CALL(gui_pane_part.scaled, GuiPanePartCfg, .pane = pane, .x = TREE_ROW_TWISTY);
    const int arrow = EMBED_CALL(gui_pane_part.scaled, GuiPanePartCfg, .pane = pane, .x = TREE_ROW_ARROW);
    EMBED_CALL(window_tree_rows.arrow, TreeRowsCfg, .raster = raster, .x = x + ((twisty - arrow) / 2),
               .y = rect.y + ((rect.height - arrow) / 2), .side = arrow, .open = row->open,
               .color = FRAME_FADED(palette->text_2, frame->side_share), .clip = pane->clip);
    x += twisty;
    // the count in a pill at the right
    const int pill_x =
        EMBED_CALL(gui_pane_part.count_draw, GuiPanePartCfg, .pane = pane, .x = TREE_ROW_PAD, .clip = rect,
                   .count = row->count, .color = row->pointed ? palette->hover : palette->line);
    const Rect text_clip =
        EMBED_CALL(raster_one.rect_intersect, RasterOneCfg,
                   .one = (Rect){rect.x, rect.y, pill_x - pad - rect.x, rect.height}, .other = pane->clip);
    (void)EMBED_CALL(gui_explorer_file.file_draw, GuiExplorerFileCfg, .pane = pane, .x = x, .name = row->name,
                     .length = row->name_length, .folder = row->path, .folder_length = row->folder_length,
                     .color = row->pointed ? palette->text : palette->text_2, .clip = text_clip);
}

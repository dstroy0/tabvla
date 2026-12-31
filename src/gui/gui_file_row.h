// tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
// SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
// gui_file_row.h: the row of a file that has rows of its own under it (gui_file_row.c). The panes of the search and of
// the references draw it
#ifndef GUI_FILE_ROW_H
#define GUI_FILE_ROW_H
#include "pane.h"

// The file of a row: its name and its folder, each with its bytes. Then how many rows it has, whether they are open,
// and whether the pointer is on the row
typedef struct
{
    const char *name;
    unsigned long long name_length;
    const char *path;
    unsigned long long folder_length;
    unsigned int count;
    int open;
    int pointed;
} GuiFileRow;

// the row `row` drawn in the rectangle of `pane`: its arrow, name and folder, and its count in a pill at the right
void gui_file_row_draw(const GuiPaneCfg *pane, const GuiFileRow *row);

#endif

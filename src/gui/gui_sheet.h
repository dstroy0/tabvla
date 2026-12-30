// tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
// SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
// gui_sheet.h: the sheet drawn over the editor: Clone Repository, Plugins, Toolchains and its forms, and New Language
// Plugin. The CLI holds what the sheet has and does each act (sheets/sheet.h). The window has the scroll, and what the
// pointer is on (gui_sheet.c)
#ifndef GUI_SHEET_H
#define GUI_SHEET_H
#include "window/work.h"

// The sizes in unscaled pixels. First the padding of the sheet, the most that its column is wide, and the height of its
// title. Then a button's height, the padding inside it, and the gap between two. Then a field's height, a group's, an
// item's and a choice's. Last the side of a switch or a mark, the width of a form's labels, and the rounding of corners
#define GUI_SHEET_PAD 24
#define GUI_SHEET_WIDTH 1040
#define GUI_SHEET_TITLE 34
#define GUI_SHEET_BUTTON 26
#define GUI_SHEET_BUTTON_PAD 12
#define GUI_SHEET_GAP 8
#define GUI_SHEET_FIELD 30
#define GUI_SHEET_GROUP 36
#define GUI_SHEET_ITEM 48
#define GUI_SHEET_CHOICE 26
#define GUI_SHEET_MARK 14
#define GUI_SHEET_LABEL 130
#define GUI_SHEET_RADIUS 5
// The form of a new plugin: the width of its labels, that of its column, and the least width of a preview beside it.
// Then a heading of the preview, a line of its texts, and the lines that the sample has room for
#define GUI_SHEET_FORM_LABEL 150
#define GUI_SHEET_FORM 440
#define GUI_SHEET_PREVIEW 240
#define GUI_SHEET_HEADING 26
#define GUI_SHEET_LINE 20
#define GUI_SHEET_SAMPLE 4ULL
// the sizes of the text of the title, of a name, and of what is under it
#define GUI_SHEET_TITLE_SIZE 18u
#define GUI_SHEET_NAME_SIZE 13u
#define GUI_SHEET_NOTE_SIZE 12u
#define GUI_SHEET_CODE_SIZE 13u

// What a point of the sheet is on, as the index that the host of the view gives back. A control of a row has the place
// of the row times GUI_SHEET_ROW_CONTROLS, and the control: one of its acts, or its switch after them. The others start
// past the last row. They are the buttons under the title, the fields, the two choices and the folder's button. Then
// come the close, the scrollbar, and the rest of the sheet
#define GUI_SHEET_ROW_CONTROLS 4u
#define GUI_SHEET_AT_SWITCH 3u
#define GUI_SHEET_AT_HEAD 0x10000u
#define GUI_SHEET_AT_FIELD 0x20000u
#define GUI_SHEET_AT_BESIDE 0x30000u
#define GUI_SHEET_AT_ELSEWHERE 0x30001u
#define GUI_SHEET_AT_FOLDER 0x30002u
#define GUI_SHEET_AT_REPLACE 0x30003u
#define GUI_SHEET_AT_CLOSE 0x40000u
#define GUI_SHEET_AT_BAR 0x50000u
#define GUI_SHEET_AT_REST 0x60000u

// the table of the sheet among the views over the editor
const WorkTable *gui_sheet_work_table(void);

#endif

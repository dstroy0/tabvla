// tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
// SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
// view_change.h: a change of many lines, made by the worker of the paste while the edits go on. The worker reads a copy
// of the pieces, and its lines go into the shadow as the text of a paste does (view_paste.h). The view then puts them
// over their span, as one step of undo (view.c)
#ifndef VIEW_CHANGE_H
#define VIEW_CHANGE_H
#include "view_types.h"

typedef enum
{
    VIEW_CHANGE_CASE,
    VIEW_CHANGE_INDENT,
    VIEW_CHANGE_COMMENT
} ViewChangeType;

// The change of the text of `view` from `from` to `to`. `mode` is the case, as view_case_change reads it. `deeper` is 1
// for an indent and 0 for the way back
typedef struct
{
    const CliView *view;
    ViewChangeType type;
    unsigned int mode;
    int deeper;
    Position from;
    Position to;
} ViewChangeCfg;

// How a change begins. SHORT is a span that the caller changes itself. BUSY is a worker that has another text still
typedef enum
{
    VIEW_CHANGE_SHORT,
    VIEW_CHANGE_BEGUN,
    VIEW_CHANGE_BUSY
} ViewChangeAnswer;

// The views alone make these calls.
//
// the change begun on the worker of the paste, which then goes on as a paste does
ViewChangeAnswer view_change_begin(const ViewChangeCfg *args);
// whether the change left each line as it was, once its worker ended
int view_change_same(void);
// where the cursor and the anchor of the begin go with the change, once its worker ended
void view_change_places(Position *cursor, Position *anchor);

#endif

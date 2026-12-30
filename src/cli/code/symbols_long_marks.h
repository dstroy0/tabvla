// tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
// SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
// symbols_long_marks.h: the marks of a long file. A mark is a line and the state that the grammar enters it in. The
// walk puts one after each CLI_LONG_PART bytes.
//
// The part of a mark goes to the next mark, or to the end of the text. A part is due where the walk must color it. A
// file with no walk is one part that is due. An edit makes the part that it is in due, and it moves the marks after it.
// The walk of a part ends at the next mark. That one is due too where the state there is another one than before.
//
// The last mark is at the last line, which has no line end. A line that comes after the text is thus walked alone
#ifndef CODE_SYMBOLS_LONG_MARKS_H
#define CODE_SYMBOLS_LONG_MARKS_H
#include "../editor/pages_follow.h"
#include "symbols_effect_walk.h"
#include "symbols_long_leaves.h"

// the bytes of one part. A part whose edits gave it less than two of them stays one part
#define CLI_LONG_PART (1u << 16u)

// One mark: its line, the place of its state among the states, and whether its part is due. Then the bytes of the part
// and where its leaves are
typedef struct
{
    unsigned int line;
    unsigned int state;
    int due;
    unsigned long long bytes;
    CliLongLeaves leaves;
} CliLongMark;

// The marks in the order of their lines, the first at line 0. The states go one after the other, each once and with its
// NUL. Both cells grow
typedef struct
{
    CliLongMark *mark;
    unsigned int count;
    unsigned int capacity;
    char *states;
    unsigned int used;
    unsigned int room;
} CliLongMarks;

// `marks` made as one part that is due, in cells of `capacity` marks and `room` bytes of states at least. 1, or 0 where
// the cells cannot meet it
int cli_long_marks_begun(CliLongMarks *marks, unsigned int capacity, unsigned int room);
// the cells of `marks` given back
void cli_long_marks_released(CliLongMarks *marks);
// the first mark whose part is due, or the count of the marks where none is
unsigned int cli_long_marks_due(const CliLongMarks *marks);
// The `bytes` bytes of the mark `at` colored to before the line `to`, where the grammar is in `state`. The text ends
// there where `ended` is 1. The caller colors no line past the next mark. Where the last part and the one before it
// have less than CLI_LONG_PART, the two become one. `leaves` tells where the leaves of the bytes are, or it is
// EMBED_NULL for a part that keeps none. 1, or 0 where the cells cannot meet a mark
int cli_long_marks_walked(CliLongMarks *marks, unsigned int at, unsigned int to, int ended, const char *state,
                          unsigned long long bytes, const CliLongLeaves *leaves);
// the marks after `edit`
void cli_long_marks_edited(CliLongMarks *marks, const CliPagesEdit *edit);

// The lines of the declarations of `walk` after `edit`. One of a line that the edit took goes to a line of the edit.
// The walk of its part then puts another one there
void cli_long_declared_edited(CliTreeWalk *walk, const CliPagesEdit *edit);
// The declarations of `walk` from `before` on put in the place of those from the line `from` to before the line `to`.
// All of the ones before it are in the order of their lines. 1, or 0 where the cells cannot meet it
int cli_long_declared_joined(CliTreeWalk *walk, unsigned int before, unsigned int from, unsigned int to);

// The bytes that one walk colors of the `size` bytes at `text`, whole lines. That is each whole line where the part
// ends with them and has less than two times CLI_LONG_PART. A line with no line end goes alone after them. Else it is
// the lines of CLI_LONG_PART bytes, or one longer line. 0 where no line ends in them
unsigned long long cli_long_cut(const char *text, unsigned long long size, int ends);

#endif

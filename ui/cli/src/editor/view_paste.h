// tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
// SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
// view_paste.h: a paste that a worker reads while the edits go on. The worker reads the clipboard into a cell. A text
// that ends there goes to the view at once. A longer one goes into the shadow of the paged text as it comes, and no
// line of the text reads it. The view then puts it in as pieces (view.c)
#ifndef VIEW_PASTE_H
#define VIEW_PASTE_H
#include "base/system_calls/system_calls.h"
#include "text/document/document.h"
#include "text/file_paging/file_paging.h"

// The bytes of a paste that the view waits for. A shorter paste is one edit, and the cell takes it whole
#define VIEW_PASTE_EDIT (8ULL << 20u)

// How the paste of the worker stands. FILLS has text in the cell alone, and LONG is a full cell, whose worker waits for
// the view. GOES_ON writes the shadow. WHOLE has all the text. STOPPED is a program that ended before its text did, or
// a clipboard with no text. UNWRITTEN is a shadow that took no write, and NO_ROOM a cell that the pool did not give
typedef enum
{
    VIEW_PASTE_NONE,
    VIEW_PASTE_FILLS,
    VIEW_PASTE_LONG,
    VIEW_PASTE_GOES_ON,
    VIEW_PASTE_WHOLE,
    VIEW_PASTE_STOPPED,
    VIEW_PASTE_UNWRITTEN,
    VIEW_PASTE_NO_ROOM
} ViewPasteState;

// One run of the shadow with a part of the paste. It has its byte there, its bytes and its line ends. Then come the
// units after its last line end. Last, its table as the parts come, and the byte of that table in the shadow, 0 for
// none.
//
// An edit of the user between two parts puts its own text there, and thus begins a next run. The tables go to the
// shadow after the last part, as a table between two parts would begin a next run too
typedef struct
{
    unsigned long long at;
    unsigned long long size;
    unsigned long long lines;
    unsigned long long units;
    FilePageTable table;
    unsigned long long table_at;
} ViewPasteStretch;

// The key of the text that the paste goes to, and the call that reads the clipboard. `ended` comes after the last read,
// or is EMBED_NULL. Its `passed` is 0 where the pool closed before the read.
//
// `direct` is 1 for a text that goes into the shadow from its first byte, with no wait for it (view_change.h)
typedef struct
{
    const char *key;
    int (*read)(const ClipboardEachCtx *args);
    void (*ended)(int passed);
    int direct;
} ViewPasteCfg;

// The paste begun on the worker, and waited for until its text ends or its cell is full. The answer is VIEW_PASTE_NONE
// where a paste goes on already or no worker starts, and the caller then pastes itself
ViewPasteState view_paste_begin(const ViewPasteCfg *args);
// the worker of a LONG paste told to write the shadow
void view_paste_go(void);
// how the paste stands, and the bytes that came so far
ViewPasteState view_paste_state(void);
unsigned long long view_paste_bytes(void);
// the text of a paste that ended in the cell, with its bytes into `size`
const char *view_paste_text(unsigned long long *size);
// the runs of a WHOLE paste, with their count into `count`
const ViewPasteStretch *view_paste_runs(unsigned int *count);
// The worker told to stop. It sees that at the next bytes of the other program, or at the end of its wait for them
void view_paste_stop(void);
// the paste stopped where it goes on, its worker waited for, and its cells given back
void view_paste_end(void);

// ---- the view's side (view.c) ----

// whether a paste of a long text goes on while the edits do. A program with no loop to call the step leaves this 0
void view_paste_later(int later);
// The end of a paste put into its text, where the worker ended. The answer is 1 where a paste goes on still. A paste
// that did not go in gives why in `err_msg`
int view_paste_step(VerbaLinea *err_msg);
// The places of the long texts that edits took out, put into their steps of undo as their workers end. The answer is 1
// where a worker goes on still. `err_msg` tells where a text did not go to the shadow (pages_taken.h)
int view_taken_step(VerbaLinea *err_msg);
// The matches of the searches on workers put into their views, and the commands of find that wait for them run. The
// answer is 1 where a search goes on still. `edited` is 1 where a command wrote into a text, and `err_msg` tells why
// one failed (pages_taken.h)
int view_sought_step(VerbaLinea *err_msg, int *edited);
// the bytes that came so far of the paste that goes on, or 0 where none does
unsigned long long view_paste_going(void);
// whether that paste is a change of many lines
int view_paste_changes(void);

#endif

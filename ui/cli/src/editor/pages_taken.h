// tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
// SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
// pages_taken.h: a long text that an edit takes out of a paged text, kept for its undo by a worker of the job ring. The
// begin takes a copy of the pieces, and the edit then goes on at once. The worker makes the table of the text from that
// copy (file_paging.h). The lines that the shadow has already stay there, and the lines of the file go into it a part
// at a time.
//
// The worker reads the file of the text. Thus no save puts a new file in its place until the worker ends, and no close
// lets the text go. The step of undo has a stand-in until the table has its place (pages_taken.c)
//
// A long copy goes to the clipboard the same way. Its worker reads the copy of the pieces, and no edit waits for it.
// A search of a long text does too, and gives its matches a part at a time. A change of many lines reads its pieces on
// the worker of the paste (view_change.h)
#ifndef PAGES_TAKEN_H
#define PAGES_TAKEN_H
#include "base/system_calls/system_calls.h"
#include "text/document/document.h"
#include "text/file_paging/file_paging.h"
#include "text/messages/messages.h"

// The answer of a begin. SHORT is a span that the caller keeps itself, and so is one that no worker can take. BEGUN is
// a span on its way. UNWRITTEN is a shadow that takes no byte, and the edit must then not go on
typedef enum
{
    PAGES_TAKEN_SHORT,
    PAGES_TAKEN_BEGUN,
    PAGES_TAKEN_UNWRITTEN
} PagesTakenAnswer;

// the span from `from` to `to` of the paged text `key`, and where the stand-in for its place goes
typedef struct
{
    const char *key;
    Position from;
    Position to;
    unsigned long long *stand_in;
} PagesTakenCfg;

// A text at its end: its stand-in, the byte of its table and its size. `table` is 0 where it did not go to the shadow.
// `kept` is then 1 where the pieces of the text stay, and a wait for the text tries again. `copied` is 1 for a copy
// that did not go to the clipboard, which no step of undo has
typedef struct
{
    unsigned long long stand_in;
    unsigned long long table;
    unsigned long long size;
    int kept;
    int copied;
} PagesTakenPlace;

// the text of the span on its way to the shadow. The call comes before the edit that takes the span out
PagesTakenAnswer pages_taken_begin(const PagesTakenCfg *args);
// whether `table` is a stand-in, and not the byte of a table
int pages_taken_stands_in(unsigned long long table);
// The place of the text of `stand_in`, after the wait for its worker. 1, or 0 where no such text is on its way. The
// caller puts the place into the step of undo, as the call forgets it
int pages_taken_waited(unsigned long long stand_in, PagesTakenPlace *place);
// The place of a text whose worker ended, with its key into the NAME_MAX_LEN bytes at `key`, and no wait. 1, or 0 where
// none ended. The call forgets it too
int pages_taken_ended(char *key, PagesTakenPlace *place);
// the text of `stand_in` forgotten, as no step of undo has it
void pages_taken_dropped(unsigned long long stand_in);
// Whether the shadow refused a text that a step of undo still needs. Its lines are in the file of the user alone, and
// auto save must not write over them
int pages_taken_unwritten(void);
// whether a worker still reads the paged text `key`, or any text for EMBED_NULL
int pages_taken_reads(const char *key);
// The wait for the workers that read the paged text `key`, which first stop where `stops` is 1. No thread with the
// claim of the pages can call it, as the workers need that claim
void pages_taken_settled(const char *key, int stops);
// The views alone make the calls before this one that begin a text or forget one, and this one.
//
// The texts on their way out of `key`, or all of them for EMBED_NULL, stopped and forgotten, with the wait for each
void pages_taken_left(const char *key);

// the call that puts a text on the clipboard, as command_line_clipboard_text_write does
typedef int (*PagesCopiedPut)(const SizeTextCtx *text);
// The text of the span on its way to the clipboard, through `put`. The call stops a long copy before it. 1, or 0 for a
// span that the caller copies itself. The views alone make this call
int pages_copied_begin(const PagesTakenCfg *args, PagesCopiedPut put);
// The wait for a long copy on its way, which a paste makes first. Any thread can make this call and the next one
void pages_copied_waited(void);
// a long copy on its way stopped, as a newer text goes to the clipboard
void pages_copied_stopped(void);

// A search of the whole paged text `key` for `needle`: the lines of the text, and the matches to stop at
typedef struct
{
    const char *key;
    const DocNeedle *needle;
    unsigned long long lines;
    unsigned long long max;
} PagesSoughtCfg;

// How a search stands: its matches so far, each `[line, from, to]` in the order of the text, and how many. `goes_on` is
// 1 while its worker looks for more. `stopped` is 1 where another call stopped it first, and the caller begins it again
typedef struct
{
    const unsigned long long (*match)[3];
    unsigned long long count;
    int goes_on;
    int stopped;
} PagesSought;

// The views alone make the calls of a search.
//
// The search begun on a worker, after the end of the one before it in the text. 1, or 0 for a text that the caller
// searches itself, as a short one
int pages_sought_begin(const PagesSoughtCfg *args);
// The search of `key` as it stands into `sought`, after the wait for its end where `waits` is 1. 1, or 0 for none. The
// matches stay there until the text lets its search go
int pages_sought_state(const char *key, int waits, PagesSought *sought);
// the search of `key` stopped and let go
void pages_sought_left(const char *key);
// the key of the search in the place `at`, into the NAME_MAX_LEN bytes at `key`. 1, or 0 where no search is there
int pages_sought_key(unsigned int at, char *key);
// The searches of `key` told to stop, with no wait. A save calls it, as no new file takes the place of one that a
// worker reads
void pages_sought_stopped(const char *key);
// The pieces of a span for a worker of another file. `ends` has the byte that the span starts at in its first line, and
// the byte that it ends at in its last. The worker stops where `stops` is not 0. The rest is of pages_taken.c
typedef struct
{
    const FilePaged *copy;
    const embed_atomic_u32 *stops;
    unsigned long long ends[2];
    unsigned int at;
} PagesRead;

// The read of a long span begun by the views. 1, or 0 for a span that the caller reads itself
int pages_read_begin(const PagesTakenCfg *args, PagesRead *read);
// whether the file stayed as the pieces name it, after the last read
int pages_read_same(const PagesRead *read);
// The end of the read, once for each begin. `passed` is 0 where the pool closed first
void pages_read_ended(const PagesRead *read, int passed);
// the places of the texts and the searches
#define PAGES_TAKEN_PLACES 8u

#endif

// tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
// SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
// pages_follow.h: the edits of a paged text, for the branch that its file has in the tree. Each edit puts its lines in
// a list of the text. The worker of the tree takes the list and walks those lines alone (symbols_long.h)
#ifndef EDITOR_PAGES_FOLLOW_H
#define EDITOR_PAGES_FOLLOW_H
#include "base/bounds/bounds.h"
#include "text/file_paging/file_paging.h"

// the max edits that a text lists. Past them, the last one grows over each edit that comes
#define CLI_PAGES_EDITS 512u

// the lines that one read of a followed text asks for at most
#define CLI_PAGES_FOLLOW_LINES 2048ULL

// one edit: the lines from `from` to before `to`, and how many lines are there after it
typedef struct
{
    unsigned long long from;
    unsigned long long to;
    unsigned long long lines;
} CliPagesEdit;

// the edits of a text in their order. Each counts its lines after the ones before it
typedef struct
{
    CliPagesEdit edit[CLI_PAGES_EDITS];
    unsigned int count;
} CliPagesEdits;

// What a text tells the tree:
//
// - `serial`: its number, which no other text of the process has. 0 for a place that no text had
// - `told`: 1 from an edit, a save or its close to the take of the worker
// - `followed`: 1 where a worker took its edits
// - `closed`: 1 where the text is not open any more
// - `base`: the stamp of the file that the list starts from, 0 where it starts from what the worker has
// - `file_stamp`: the stamp of its file, as the text opened it or saved it
// - `changes`: how many edits it had. `begun` is that count at the begin of the last save, and `saved` at the begin of
//   the last save that ended
typedef struct
{
    unsigned long long serial;
    int told;
    int followed;
    int closed;
    unsigned long long base;
    unsigned long long file_stamp;
    unsigned long long changes;
    unsigned long long begun;
    unsigned long long saved;
    CliPagesEdits edits;
} CliPagesFollowed;

// the news of one text, with the whole path of its file. `clean` is 1 where the file has the text as it is
typedef struct
{
    unsigned long long serial;
    char path[PATH_MAX_LEN];
    int closed;
    int clean;
    unsigned long long base;
    unsigned long long file_stamp;
    CliPagesEdits edits;
} CliPagesNews;

// How a read of a followed text went. It gave the lines, or a list of edits comes first, or the index goes on, or the
// text is not open any more
typedef enum
{
    CLI_PAGES_FOLLOW_GONE = 0,
    CLI_PAGES_FOLLOW_READ,
    CLI_PAGES_FOLLOW_EDITED,
    CLI_PAGES_FOLLOW_INDEXES
} CliPagesFollowAnswer;

// One read of whole lines from `from` to before `to`, each with its line end, into the `capacity` bytes at `text`. It
// stops once it has `enough` bytes. `lines` of them are `size` bytes, and `ended` is 1 where the text ends with them.
//
// A line past the capacity gives one line of no bytes, and `longer` is then 1. The key of the text goes into `key`
typedef struct
{
    unsigned long long serial;
    unsigned long long from;
    unsigned long long to;
    char *text;
    unsigned long long capacity;
    unsigned long long enough;
    unsigned long long size;
    unsigned long long lines;
    int ended;
    int longer;
    char key[NAME_MAX_LEN];
} CliPagesFollowRead;

// `edit` put after the edits of the list. It joins the last one where the two touch, or where the list is full
// (pages_follow.c)
void cli_pages_edit_listed(CliPagesEdits *edits, const CliPagesEdit *edit);

// The calls below are jobs of the pages (cli_pages.c).
//
// whether a paged text of the file at the whole path `full` is open
int cli_pages_opened(const char *full);
// the index that the walk of the tree made of the file at the whole path `full` with the stamp `stamp`, for its open
void cli_pages_starts_walked(const char *full, unsigned long long stamp, const FilePageStarts *starts);
// The news of the text with the least serial past `after`, with no edit taken: 1, or 0 where no text has news
int cli_pages_news_next(CliPagesNews *news, unsigned long long after);
// the news of the text `news->serial` taken, and its list empty: 1, or 0 where the text is not open any more
int cli_pages_news_take(CliPagesNews *news);
// The news of the text `serial` let go, as no branch follows it. A text that its file has as it is starts its list
// from that file
void cli_pages_news_settled(unsigned long long serial);
// the lines of `read` from its text
CliPagesFollowAnswer cli_pages_follow_read(CliPagesFollowRead *read);
// the lines of `read` from an open text of the file at `path`, with its edits. 1, or 0 where none is open
int cli_pages_open_read(const char *path, CliPagesFollowRead *read);

#endif

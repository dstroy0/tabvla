// tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
// SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
// history.h: Local History (history.c): each file of a tree as it was at each save, stored in tabvla's own folder apart
// from git. The reader can see and take back a version that git never saw. Each file keeps its newest 100 saves.
//
// A save stores the bytes that it took out, and no copy of the file. An older text comes from the file on the disk and
// those (history_back.h). Where another program changes the file, its history starts again.
//
// The saves of a file are in history/<tree>/<file>/<milliseconds>.back under tabvla's folder. A hash of its path names
// the tree and the file, and the file's name goes after the hash too. A `.txt` there is a whole text that an earlier
// tabvla stored. It stays until newer saves take its place
#ifndef HISTORY_H
#define HISTORY_H
#include "history_back.h"
#include "base/system_calls/command_line_base.h"
#include "embed_dispatch_layout.h"
#include "text/file_paging/file_saving.h"

typedef struct CliHistoryCfg CliHistoryCfg;
typedef struct CliHistoryFileCfg CliHistoryFileCfg;

// a text of this many bytes or more opens in a file of its own, and no call reads it into a cell
#define CLI_HISTORY_LONG (1ULL << 20u)

// A short file as it is before its save. `was` is the path of a copy, which goes away after the save. `mark` is the
// mark of the file
typedef struct
{
    char was[PATH_MAX_LEN];
    unsigned long long mark;
    int there;
} CliHistoryBefore;

// the text of the save stored at `at` put into `out`: 1, or 0 with why given
int cli_history_read(const CliHistoryCfg *args);
// the stamps of the saves of the file at `path` under the tree at `root`, the oldest first, into `stamps_out`,
// `capacity` of them at max. How many the call wrote, 0 where the file has none
typedef struct
{
    const char *root;
    const char *path;
    unsigned long long *stamps_out;
    unsigned int capacity;
} CliHistoryStampsCfg;
unsigned int cli_history_stamps(const CliHistoryStampsCfg *args);

// The save of a paged file at `path` under the tree at `root`. `taken` takes one range of it on the worker of the save,
// into `spill`. `paged_kept` then stores the save `save`, and the spill ends. 1, or 0
void cli_history_taken(const CliHistoryFileCfg *args);
int cli_history_paged_kept(const CliHistoryFileCfg *args);
// The save of a short file. `before_taken` copies the file as it is into `before`, and `short_kept` stores the save
// after the write. `before_gone` removes the copy after a refused write too. 1, or 0
int cli_history_before_taken(const CliHistoryFileCfg *args);
int cli_history_short_kept(const CliHistoryFileCfg *args);
void cli_history_before_gone(CliHistoryBefore *before);
// whether the save of the stamp `at` needs a file of its own, as its text or the file now is long
int cli_history_long(const CliHistoryFileCfg *args);
// The text of the file at `path` as the save of the stamp `at` left it, into the file at `to`. For a long file a worker
// makes the call. 1, or 0
int cli_history_text(const CliHistoryFileCfg *args);

struct CliHistoryFileCfg
{
    const char *root;
    const char *path;
    const FileSavingWrittenCfg *save;
    CliHistorySpill *spill;
    const FilePageSpan *span;
    CliHistoryBefore *before;
    unsigned long long at;
    const char *to;
};

struct CliHistoryCfg
{
    const char *root;
    const char *path;
    VerbaLinea *err_msg;
    VerbaLinea *out;
    unsigned long long at;
};

typedef struct
{
    int (*read)(const CliHistoryCfg *args);
} CliHistoryNs;
EMBED_TABLE_LAYOUT(CliHistoryNs, read);
EMBED_TABLE_STORAGE CliHistoryNs cli_history EMBED_UNUSED = {
    .read = cli_history_read,
};

typedef struct
{
    unsigned int (*stamps)(const CliHistoryStampsCfg *args);
} CliHistoryStampsNs;
EMBED_TABLE_LAYOUT(CliHistoryStampsNs, stamps);
EMBED_TABLE_STORAGE CliHistoryStampsNs cli_history_stamps_table EMBED_UNUSED = {
    .stamps = cli_history_stamps,
};

#endif

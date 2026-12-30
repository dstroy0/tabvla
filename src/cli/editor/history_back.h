// tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
// SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
// history_back.h: the records of Local History (history_back.c). No copy of a file goes into it.
//
// A save stores a record, `<milliseconds>.back` in the folder of the file. The record has the changes of the save, and
// the bytes that they took out. The file on the disk is the newest text. An older one comes from it, with the records
// undone from the newest back.
//
// A record has the mark of the file before its save, and the one after it. Each record thus fits the one before it, and
// the newest fits the file. Where another program changed the file, no record fits it, and the history starts again.
//
// Each call here takes CLI_BACK_CELL bytes of the pool at most, for a file of any size and for any count of changes.
// A list goes to the disk, and a call reads it a window at a time
#ifndef HISTORY_BACK_H
#define HISTORY_BACK_H
#include "platform/platform.h"
#include "text/file_paging/file_saving.h"

// The bytes that a call reads of a file at a time, and those that it writes at a time. The cell is all that it takes of
// the pool
#define CLI_BACK_WINDOW (1ULL << 16u)
#define CLI_BACK_STAGE (1ULL << 18u)
#define CLI_BACK_CELL ((4ULL * CLI_BACK_WINDOW) + CLI_BACK_STAGE)

// the ranges of a spill that wait for one write
#define CLI_BACK_SPILL_SPANS 256u

typedef struct CliHistoryBackCfg CliHistoryBackCfg;

// The ranges that a save takes from the file of its text, as they go to the file at `path`. `used` of them wait in
// `span`. `begun` is 1 while that file is there, and `failed` is 1 where the disk refused a write
typedef struct
{
    char path[PLATFORM_PATH_BYTES];
    FilePageSpan span[CLI_BACK_SPILL_SPANS];
    unsigned int used;
    int begun;
    int failed;
} CliHistorySpill;

// the file of the ranges made at `path`, with none in it: 1, or 0
int cli_history_spill_begun(CliHistorySpill *spill, const char *path);
// one more range of the save
void cli_history_spill_put(CliHistorySpill *spill, const FilePageSpan *span);
// the file of the ranges gone, where it is there still
void cli_history_spill_ended(CliHistorySpill *spill);

// The save of a paged text stored in `folder` as the record of the stamp `at`, from `save` and the ranges in `spill`.
// `stamps` has the `count` records there, the oldest first. The first record of a file goes in as two, and the one at
// `at` is then the file before the save. A save that changed no byte gives the newest record its new mark alone. 1, or
// 0 where nothing went in
int cli_history_back_paged(const CliHistoryBackCfg *args);
// The same for a short file. `was` is a copy of the file before the save, of the mark `mark`, and `path` is the file
// after it
int cli_history_back_short(const CliHistoryBackCfg *args);
// The place among `stamps` of the oldest record that leads back from the file at `path`. It is `count` where not even
// the newest one fits the file
unsigned int cli_history_back_oldest(const CliHistoryBackCfg *args);
// the bytes of the text that the save of the stamp `at` left, into `size_out`: 1, or 0 where no such record is there
int cli_history_back_size(const CliHistoryBackCfg *args);
// the text of the file at `path` as the save of the stamp `at` left it, written into the file at `to`: 1, or 0
int cli_history_back_write(const CliHistoryBackCfg *args);

struct CliHistoryBackCfg
{
    const char *folder;
    const unsigned long long *stamps;
    unsigned int count;
    const FileSavingWrittenCfg *save;
    CliHistorySpill *spill;
    const char *was;
    unsigned long long mark;
    const char *path;
    const char *to;
    unsigned long long at;
    unsigned long long *size_out;
};

#endif

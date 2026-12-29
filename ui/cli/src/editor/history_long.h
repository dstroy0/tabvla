// tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
// SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
// history_long.h: Local History of a long file (history_long.c). No copy of the file goes into it.
//
// A save stores a record, `<milliseconds>.back` in the folder of the file's snapshots. The record has the changes of
// the save, and the bytes that they took out. The file on the disk is the newest text. An older one comes from it, with
// the records undone from the newest back.
//
// A record has the mark of the file before its save, and the one after it. Each record thus fits the one before it, and
// the newest fits the file. Where another program changed the file, no record fits it, and the history starts again
#ifndef HISTORY_LONG_H
#define HISTORY_LONG_H
#include "text/file_paging/file_saving.h"

typedef struct CliHistoryLongCfg CliHistoryLongCfg;

// The save of `save` stored in `folder` as the record of the stamp `at`. `stamps` has the `count` records there, the
// oldest first. The first record of a file goes in as two, and the one at `at` is then the file before the save. A save
// that changed no byte gives the newest record its new mark alone. 1, or 0 where the system refused a write
int cli_history_long_save(const CliHistoryLongCfg *args);
// The place among `stamps` of the oldest record that leads back from the file at `path`. It is `count` where not even
// the newest one fits the file
unsigned int cli_history_long_oldest(const CliHistoryLongCfg *args);
// the text of the file at `path` as the save of the stamp `at` left it, written into the file at `to`: 1, or 0
int cli_history_long_write(const CliHistoryLongCfg *args);

struct CliHistoryLongCfg
{
    const char *folder;
    const unsigned long long *stamps;
    unsigned int count;
    const FileSavingWrittenCfg *save;
    const char *path;
    const char *to;
    unsigned long long at;
};

#endif

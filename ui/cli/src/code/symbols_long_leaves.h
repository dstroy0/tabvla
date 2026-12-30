// tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
// SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
// symbols_long_leaves.h: the leaves of a long file, packed, on the disk. The walk of the file colors each part once and
// puts its leaves here. A search then takes them, and it colors no part that the walk colored.
//
// Each walk of a file makes a file of its own under `leaves` in tabvla's folder, and the next walk removes it. The mark
// of a part tells where its leaves are (symbols_long_marks.h). An edit takes them from the mark, and a reader colors
// that part alone. Thus the file never grows after its walk.
//
// A hash of the text of a part tells its leaves from those of another text. A reader that has other bytes than the walk
// had takes no leaves
#ifndef CODE_SYMBOLS_LONG_LEAVES_H
#define CODE_SYMBOLS_LONG_LEAVES_H
#include "base/system_calls/command_line_base.h"

// Where the leaves of one part are: `bytes` packed bytes from the byte `at` of the file, for `count` leaves of the text
// with the hash `hash`. `bytes` is 0 where the part keeps none
typedef struct
{
    unsigned long long at;
    unsigned long long hash;
    unsigned int bytes;
    unsigned int count;
} CliLongLeaves;

// The file of the leaves of one walk: its path, the bytes in it, and whether it is there
typedef struct
{
    char path[PATH_MAX_LEN];
    unsigned long long used;
    int begun;
} CliLongLeavesFile;

// A new file for a walk. The first call of the process removes the files of the processes that do not run any more. 1,
// or 0 where the disk refused it, and the walk then keeps no leaves
int cli_long_leaves_begun(CliLongLeavesFile *file);
// The packed bytes of a part put after those there, with their place into `leaves`. 1, or 0 where the disk refused
// them, and the part then keeps none
int cli_long_leaves_put(CliLongLeavesFile *file, const unsigned char *packed, CliLongLeaves *leaves);
// the packed bytes of a part read into `packed`, a cell of `leaves->bytes` bytes: 1, or 0
int cli_long_leaves_read(const char *path, const CliLongLeaves *leaves, unsigned char *packed);
// the file removed, where it is there
void cli_long_leaves_ended(CliLongLeavesFile *file);

#endif

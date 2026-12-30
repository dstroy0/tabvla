// tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
// SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
// symbols_parts.h: the leaves of a text of any size, a part at a time. A part ends between two statements at the top of
// the file, and thus a function is whole in its part. A reader takes one part, and the next part takes its room
// (symbols_parts.c)
#ifndef CODE_SYMBOLS_PARTS_H
#define CODE_SYMBOLS_PARTS_H
#include "symbols_internal.h"
#include "symbols_long.h"

// the bytes that a read adds to a part, and the most bytes of a part, each a power of two
#define CLI_PARTS_BATCH (1ULL << 18u)
#define CLI_PARTS_TEXT (1ULL << 24u)
// The leaves after which a part ends inside a region of no function, as a table of numbers can take a whole file
#define CLI_PARTS_LEAVES (1u << 17u)

// The parts of one text. `read` is the part that the reader has: its text, its leaves, and their lines in the file.
// `declared` of it can take the declarations, as for cli_symbols_leaves_declare. `refused` is 1 where the text did not
// read or a part had no room, and the parts end there.
//
// The rest belongs to the read. The text comes from `source` where that is one, else from the open text of the file at
// `full`, else from that file. `kept` leaves and `size` bytes are in the cells, and `from` is the next byte. The scan
// reads each leaf once: `scanned` of them, and the last places where a part can end, `cut` and `forced`.
//
// `stored` is the last part that the walk of the file kept. Its leaves come from there where the text did not change,
// and the colorer reads the other parts.
//
// `depth` is the regions open there, and `pending` is 1 after the first leaf of a statement that did not end. `heads`
// is 1 where that statement declares a function, and `inside` where the open region is of one. `carried` is 1 where
// the next line belongs to the directive before it. Each open condition keeps the depth at its start in `outer`, as
// its arms can each open the same region
typedef struct
{
    CliLeafRead read;
    int refused;
    const char *path;
    char full[PATH_MAX_LEN];
    const char *source;
    unsigned long long source_size;
    int opened;
    int ended;
    char *text;
    unsigned long long capacity;
    unsigned long long size;
    unsigned long long from;
    char state[CLI_SYMBOLS_STATE];
    CliLeafNames names;
    unsigned int kept;
    unsigned int scanned;
    unsigned int cut;
    unsigned int forced;
    unsigned int depth;
    int pending;
    int heads;
    int inside;
    int carried;
    unsigned int outer[CLI_EFFECT_DEPTH];
    unsigned int conditions;
    CliLongPartRead stored;
} CliLeafParts;

// whether the text of the file at the whole path `full` is one for parts: it is past CLI_SYMBOLS_LARGEST, or it is open
// as pages. `source_size` is the size of a text that the caller has, 0 for none
int cli_leaf_parts_wanted(const char *full, unsigned long long source_size);

// The parts begun of the tree's file at `path`, its whole path `full`. `source` is a text of `source_size` bytes that
// the caller has, EMBED_NULL for none. 1, or 0 where the cells have no room. The caller ends them in both cases
int cli_leaf_parts_begin(CliLeafParts *parts, const char *path, const char *full, const char *source,
                         unsigned long long source_size);

// the next part into `read`: 1, or 0 where the text has no more or `refused` is 1
int cli_leaf_parts_next(CliLeafParts *parts);

// the bytes that the parts colored since the process began, where the walk kept no leaves of them
unsigned long long cli_leaf_parts_bytes(void);

// the cells of the parts given back
void cli_leaf_parts_end(CliLeafParts *parts);

#endif

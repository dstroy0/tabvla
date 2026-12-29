// tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
// SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
// symbols_stored.h: the leaves that a branch of the tree keeps. The walk of a file packs its leaves as the colorer
// passes them, and a reader of the same text takes them from the branch. Thus one walk colors the file, and no reader
// does it again
#ifndef CLI_SYMBOLS_STORED_H
#define CLI_SYMBOLS_STORED_H
#include "symbols_internal.h"

// The max bytes that the packed leaves of one file take, and those of the whole tree. A file past either keeps its
// declarations alone, and a reader colors it again
#define CLI_LEAVES_PACKED (2u << 20u)
#define CLI_LEAVES_STORED (64ULL << 20u)

typedef struct CliLeavesTextCtx CliLeavesTextCtx;
typedef struct CliLeavesPackCtx CliLeavesPackCtx;
typedef struct CliLeavesStoredCtx CliLeavesStoredCtx;

// The leaves of one text as they come. That is the line in hand, and the packed bytes at their max with how many. Also
// the byte of the text that they go up to, how many leaves, and whether the room or the classes refused one
struct CliLeavesPack
{
    CliLeafRead line;
    CliLeafNames names;
    const char *text;
    unsigned long long size;
    unsigned char *packed;
    unsigned int bytes;
    unsigned int count;
    unsigned long long byte;
    int refused;
    // the class that a leaf of the same roles had last, by a hash of them. Any value is a right start
    unsigned char near[64];
};

// What tells one text of a path from another, one word. It takes in each byte of the text, its size, and the generation
// of the languages. One path opens in one language for as long as that generation is in place
unsigned long long cli_leaves_hash(const CliLeavesTextCtx *args);
// A pack begun for the text. Its packed bytes go to `packed`, a cell of CLI_LEAVES_PACKED bytes
void cli_leaves_pack_begun(const CliLeavesPackCtx *args);
// one line of leaves put after those before. The context is the pack
void cli_leaves_pack_line(const CliLeavesEachCfg *args);
// The pack ended, and its cell of a line given back. 1 where it has each leaf of the text, else 0
int cli_leaves_pack_ended(CliLeavesPack *pack);
// The leaves of the text into `read`, from the branch of the tree at `path`. 1, or 0 where the branch keeps none of
// this text by this grammar, or the cells cannot meet them
int cli_leaves_stored(const CliLeavesStoredCtx *args);

struct CliLeavesTextCtx
{
    const char *text;
    unsigned long long size;
};

struct CliLeavesPackCtx
{
    CliLeavesPack *pack;
    const char *text;
    unsigned long long size;
    unsigned char *packed;
};

struct CliLeavesStoredCtx
{
    const char *path;
    const char *text;
    unsigned long long size;
    CliLeafRead *read;
};

#endif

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

// the types that the declarations of all languages name, and the bytes of the longest with its NUL
#define CLI_LEAF_TYPES 254u
#define CLI_LEAF_TYPE_BYTES 64u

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
    unsigned int room;
    unsigned int bytes;
    unsigned int count;
    unsigned long long byte;
    int refused;
    // the class that a leaf of the same roles had last, by a hash of them. Any value is a right start
    unsigned char near[64];
};

// the number of a type that has no room. A pack refuses its leaf, and a reader then colors the text
#define CLI_LEAF_TYPE_NONE 255u

// the number of the type `type`, from 1 on, the same for as long as the process runs, or CLI_LEAF_TYPE_NONE
unsigned int cli_leaf_type_placed(const char *type);
// the text of the type of the number `type`, or EMBED_NULL for 0
const char *cli_leaf_type_text(unsigned int type);

// What tells one text of a path from another, one word. It takes in each byte of the text, its size, and the generation
// of the languages. One path opens in one language for as long as that generation is in place
unsigned long long cli_leaves_hash(const CliLeavesTextCtx *args);
// A pack begun for the text. Its packed bytes go to `packed`, a cell of `room` bytes
void cli_leaves_pack_begun(const CliLeavesPackCtx *args);
// one line of leaves put after those before. The context is the pack
void cli_leaves_pack_line(const CliLeavesEachCfg *args);
// The pack ended, and its cell of a line given back. 1 where it has each leaf of the text, else 0
int cli_leaves_pack_ended(CliLeavesPack *pack);
// The leaves of `bytes` packed bytes put after those of `read`, which has room for them. The text that they are of
// starts at the byte `base` of its text and at its line `lines`. Each declaration goes to `declared` of the read. The
// caller counts the last line where it has no line end
void cli_leaves_unpacked(const unsigned char *packed, unsigned int bytes, CliLeafRead *read);
// room in the cell of `read` for `count` more leaves: 1, or 0 where it is at its max or the cells refuse it
int cli_leaves_room(CliLeafRead *read, unsigned int count);
// whether a line of the text is longer than the colorer reads
int cli_leaves_cut(const char *text, unsigned long long size);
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
    unsigned int room;
};

struct CliLeavesStoredCtx
{
    const char *path;
    const char *text;
    unsigned long long size;
    CliLeafRead *read;
    // where each declaration of the text goes, or EMBED_NULL
    Declared each;
    void *context;
};

#endif

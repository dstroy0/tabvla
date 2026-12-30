// tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
// SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
// symbols_tree.h: what the tree's sources share. That is its stored branches, each with its declarations in a cell of
// its own. Also the ring of jobs that runs every read and write of them. Also whether a walk goes
#ifndef SYMBOLS_TREE_H
#define SYMBOLS_TREE_H
#include "../../../../includes/develop/code/symbols.h"
#include "embed_dispatch_layout.h"

typedef struct CliSymbolsTreeBranchScratchCfg CliSymbolsTreeBranchScratchCfg;
typedef struct CliSymbolsTreeCountCfg CliSymbolsTreeCountCfg;
typedef struct CliSymbolsTreePathCfg CliSymbolsTreePathCfg;
typedef struct CliSymbolsTreeBranchPathCfg CliSymbolsTreeBranchPathCfg;
typedef struct CliSymbolsTreeCfg CliSymbolsTreeCfg;
typedef struct CliSymbolsTreeFileCfg CliSymbolsTreeFileCfg;
typedef struct CliSymbolsTreeAtCfg CliSymbolsTreeAtCfg;

// what a branch's closest parent reads at the tree's top. Also what it reads where it is on a mount beside the tree,
// whose folders have no branch
#define CLI_BRANCH_TOP BRANCHES_MAX
#define CLI_BRANCH_MOUNTED (BRANCHES_MAX + 1u)

// One declaration stored: its name among its file's cell, what it is among the same cell, and its line
typedef struct
{
    unsigned int name;
    unsigned int length;
    unsigned int type;
    unsigned int line;
} CliDeclaration;

// One stored branch, a file or the folder of one. That is a movable cell of its own that holds its declarations, then
// its path, then their names, reached only through the cells' guard. Also its bytes, its path's place in the cell,
// whether it is, and whether it is a folder. Then whether a walk read what it declares, and the stamp of the file as
// last seen, 0 until then. Also its count of declarations, whether a listing or a walk saw it, its closest parent, and
// how many branches are under a folder.
//
// The leaves of the file go packed at the end of the cell, after its `bytes`. Those are `leaves` bytes for `leaf_count`
// leaves, 0 where the branch keeps none. The size and the hash tell the text that they are of (symbols_stored.h).
//
// A long file has a worker of its own (symbols_long.h). `awaits` is the mark for it, 2 where a search waits for that
// file, and `awaited` the stamp of the
// file at the last mark, 0 for none.
//
// `unread` tells why the last walk left the file with no names (SymbolsUnread).
//
// The code uses a freed place again, and a branch keeps its place for as long as it exists
typedef struct
{
    const CarcerMovableEntry *cell;
    unsigned int bytes;
    unsigned int path;
    int used;
    int folder;
    int walked;
    unsigned long long written;
    unsigned int count;
    int seen;
    unsigned int parent;
    unsigned int below;
    unsigned int leaves;
    unsigned int leaf_count;
    unsigned long long text_size;
    unsigned long long text_hash;
    int awaits;
    unsigned long long awaited;
    int unread;
} CliTreeBranch;

// `run` with `context` run as one job of the tree, after the jobs pushed before it, and returned from as it ends.
// A job that runs a job of the tree runs it at once (symbols.c)
void cli_tree_run(void (*run)(void *context), void *context);

// The packed leaves asked of the branch at `path` for a text of `size` bytes. The first ask has no room in `packed`,
// and it gets their bytes and count. The second has the room and the hash of the text, and it gets the leaves
typedef struct
{
    const char *path;
    unsigned long long size;
    unsigned long long hash;
    unsigned char *packed;
    unsigned int bytes;
    unsigned int count;
    int found;
} CliTreeLeaves;

// one ask as one job of the tree. 1, or 0 where the branch keeps no leaves of that text
int cli_tree_leaves_read(CliTreeLeaves *leaves);

// the branch at the place `file`, read into `branch_out`. The caller runs in a job of the tree for this call and
// each below
// (symbols.c)
void cli_branch_read(const CliSymbolsTreeAtCfg *args);
// `branch` written at the place `file`
void cli_branch_write(const CliSymbolsTreeAtCfg *args);
// a cell for a reader to scan a file's cell in, sized for the largest stored, EMBED_NULL where the cells cannot meet
// it. A reader scans its copy: a stored cell moves, and the guard is the only way to it
char *cli_branch_copy_alloc(void);
// a copy's path
const char *cli_branch_copy_path(const CliSymbolsTreeBranchScratchCfg *args);
// a copy's declarations
const CliDeclaration *cli_branch_copy_declarations(const CliSymbolsTreeBranchScratchCfg *args);
// a stored file's path, copied into `path`, sized for PATH_MAX_LEN
void cli_branch_path_read(const CliSymbolsTreeBranchPathCfg *args);
// the branch of `path` found, joined where none is, with every folder down to it joined as it goes, a cell of its path
// alone. Its place, or BRANCHES_MAX where the table or the cells cannot meet it
unsigned int cli_branch_get(const CliSymbolsTreePathCfg *args);
// the place of a path's branch, BRANCHES_MAX where the tree stores none
unsigned int cli_branch_exists(const CliSymbolsTreePathCfg *args);

struct CliSymbolsTreeBranchScratchCfg
{
    const CliTreeBranch *branch;
    const char *scratch_read;
};

struct CliSymbolsTreeCountCfg
{
    unsigned int *count;
    unsigned long long *bytes_u64s;
};

struct CliSymbolsTreePathCfg
{
    const char *path;
    int folder;
};

struct CliSymbolsTreeBranchPathCfg
{
    const CliTreeBranch *branch;
    char *path_out;
};

struct CliSymbolsTreeCfg
{
    unsigned int bytes;
};

struct CliSymbolsTreeFileCfg
{
    unsigned int file;
};

struct CliSymbolsTreeAtCfg
{
    unsigned int file;
    CliTreeBranch *branch_out;
    const CliTreeBranch *branch;
};

typedef struct
{
    void (*branch_read)(const CliSymbolsTreeAtCfg *args);
    void (*branch_write)(const CliSymbolsTreeAtCfg *args);
} CliSymbolsTreeAtNs;
EMBED_TABLE_LAYOUT(CliSymbolsTreeAtNs, branch_read, branch_write);
EMBED_TABLE_STORAGE CliSymbolsTreeAtNs cli_symbols_tree_at EMBED_UNUSED = {
    .branch_read = cli_branch_read,
    .branch_write = cli_branch_write,
};

typedef struct
{
    const char *(*branch_copy_path)(const CliSymbolsTreeBranchScratchCfg *args);
    const CliDeclaration *(*branch_copy_declarations)(const CliSymbolsTreeBranchScratchCfg *args);
} CliSymbolsTreeBranchScratchNs;
EMBED_TABLE_LAYOUT(CliSymbolsTreeBranchScratchNs, branch_copy_path, branch_copy_declarations);
EMBED_TABLE_STORAGE CliSymbolsTreeBranchScratchNs cli_symbols_tree_branch_scratch EMBED_UNUSED = {
    .branch_copy_path = cli_branch_copy_path,
    .branch_copy_declarations = cli_branch_copy_declarations,
};

typedef struct
{
    void (*branch_path_read)(const CliSymbolsTreeBranchPathCfg *args);
} CliSymbolsTreeBranchPathNs;
EMBED_TABLE_LAYOUT(CliSymbolsTreeBranchPathNs, branch_path_read);
EMBED_TABLE_STORAGE CliSymbolsTreeBranchPathNs cli_symbols_tree_branch_path EMBED_UNUSED = {
    .branch_path_read = cli_branch_path_read,
};

typedef struct
{
    unsigned int (*branch_get)(const CliSymbolsTreePathCfg *args);
    unsigned int (*branch_exists)(const CliSymbolsTreePathCfg *args);
} CliSymbolsTreePathNs;
EMBED_TABLE_LAYOUT(CliSymbolsTreePathNs, branch_get, branch_exists);
EMBED_TABLE_STORAGE CliSymbolsTreePathNs cli_symbols_tree_path EMBED_UNUSED = {
    .branch_get = cli_branch_get,
    .branch_exists = cli_branch_exists,
};

#endif

// tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
// SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
// symbols_find.h: the calls of symbols.c that keep no state. Each call reads its values from its arguments
// alone. The state machine is in symbols.c.
#ifndef CODE_SYMBOLS_FIND_H
#define CODE_SYMBOLS_FIND_H
#include "base/callback_cfg/callback_cfg.h"
#include "base/job_ring/job_ring.h"
#include "base/pool/pool.h"
#include "base/sort/sort.h"
#include "base/system_calls/command_line_base.h"
#include "../../../../includes/develop/code/symbols.h"
#include "text/edits.h"
#include "text/json_tree/json_tree.h"
#include "text/messages/messages.h"
#include "text/sift.h"
#include "text/text.h"
#include "../builds/compile_db.h"
#include "../editor/files.h"
#include "embed_dispatch_layout.h"
#include "symbols_internal.h"
#include "symbols_tree.h"

// One declaration found: its points, its file and its place among its file's declarations
typedef struct
{
    long long points;
    unsigned int file;
    unsigned int symbol;
} CliScored;

// the max bytes of a declaration's line written with it, and the max bytes of a file read for that line
#define CLI_SYMBOL_LINE_MAX 240ULL

// the max bytes of the lines that symbols_find_lines_alloc gives
#define CLI_SYMBOL_LINES_MAX (1ULL << 20u)

typedef struct
{
    const char *path;
    unsigned int line;
    VerbaLinea *out;
    const CliTreeBranch *branch;
    unsigned int symbol;
    const CliTreeBranch *one;
    unsigned int one_at;
    const CliTreeBranch *other;
    unsigned int other_at;
    unsigned int bytes;
    const CliScored *one_scored_pointer;
    const CliScored *other_scored_pointer;
    const CarcerMovableEntry *found;
    unsigned int count;
    unsigned int capacity;
} SymbolsFindCtx;

// the declaration's own line, `line` counted from 0 in the file at `path`, without the whitespace at either end and
// cut to CLI_SYMBOL_LINE_MAX bytes. A file without that line, or a file the call cannot read, gives nothing
void symbols_find_line_write(const SymbolsFindCtx *args);

// `lines` lines of the file at `path` from `line` on, counted from 0, in a cell that the caller gives back. Their
// bytes go into `size_out`, CLI_SYMBOL_LINES_MAX at most. EMBED_NULL where the file has no such line, or the call
// cannot read it. The call finds the line a window at a time, and thus a file of any size takes one cell of that size.
// A file open in a view with edits gives the lines of that text
char *symbols_find_lines_alloc(const char *path, unsigned int line, unsigned int lines, unsigned long long *size_out);

// the max bytes of a file that symbols_find_name_in_file reads at a time
#define CLI_SYMBOL_FIND_WINDOW (1ULL << 20u)

// whether the bytes of the file at `path` hold the `length` bytes of `name`. The call reads a window at a time, and
// thus a file of any size takes one cell of CLI_SYMBOL_FIND_WINDOW. 0 where the call cannot open the file, and 1 where
// the cells have no window for it, because the file can then have the name
int symbols_find_name_in_file(const char *path, const char *name, unsigned long long length);

// two runs of bytes in two stored files' cells ordered by their first difference over the shorter
int symbols_find_bytes_order(const SymbolsFindCtx *args);

// two texts in two stored files' cells ordered: a text with its terminator differs from another there at the latest
int symbols_find_text_order(const SymbolsFindCtx *args);

#endif

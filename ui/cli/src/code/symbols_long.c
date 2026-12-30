// tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
// SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
// symbols_long.c: the walk of the long files of the tree, on a worker of its own.
//
// The mark of a file is in its branch, and thus the tree is the queue. It has a place for each file that it can name,
// and no caller waits for room. The worker takes the next marked branch until none has a mark.
//
// It walks a file once, some parts at the same time (symbols_long_lanes.h), and keeps their marks
// (symbols_long_marks.h). Between some parts it lets its pass of the pool go. It also asks the tree whether the walk
// is still due.
//
// The state that a part starts in comes from the part before it. The lanes start each part after the first in the
// state `root`, which code mostly has at the end of a line. The worker joins the parts in their order. It takes one
// alone where the part before it ended in that state, and else it colors the part again. One such miss ends the round,
// and the next round has one part. A round then doubles for as long as no part misses
//
//
// An open text of the file lists its edits (pages_follow.h). The worker takes the list, moves the marks and the
// declarations after each edit, and walks the parts of the edits alone. It reads their lines from the text. A save
// changes no line. Thus the branch gets the stamp of the new file, and no walk begins
#include "symbols_long.h"
#include "base/job_ring/job_workers.h"
#include "platform/platform.h"
#include "../editor/pages.h"
#include "symbols_branch.h"
#include "symbols_long_lanes.h"
#include "symbols_long_marks.h"

// the long files whose marks stay between two walks
#define CLI_LONG_KEPT 64u

// the parts between two asks whether the walk is still due
#define CLI_LONG_ASKS 16u

// The watch can see a change of a file before the open text of it does. The worker then gives the text this long to
// tell its new lines, and walks the whole file where it tells none
#define CLI_LONG_TELL_MS 10u
#define CLI_LONG_TELLS 25u

// the time between two asks of a search whether the walk of its file ended
#define CLI_LONG_WAIT_MS 2u

// 1 from the push of the worker's job to the end of that job
static embed_atomic_u32 s_long_going;

// 1 where a text has news since the worker looked last
static embed_atomic_u32 s_long_news;

// the bytes that the worker colored
static embed_atomic_u64 s_long_bytes;

// 1 once the worker runs
static embed_atomic_u32 s_long_started;

// one mark as a job of the tree, and whether its caller pushes the job of the worker. `again` is 1 for a file that the
// worker must walk at a stamp that it had before
typedef struct
{
    const char *path;
    unsigned long long written;
    unsigned long long generation;
    int again;
    int push;
} CliLongMarked;

// A long file that the worker walked. It has the path in the tree and the whole path, the generation of the tree, and
// the stamp of the branch. `serial` is the open text that the branch follows, 0 for the file itself. The cell has the
// marks, and then their states. `leaves` is the file with the leaves of the marks. Only a job of the tree changes a
// place, because a search reads it in one
typedef struct
{
    int used;
    char path[PATH_MAX_LEN];
    char full[PATH_MAX_LEN];
    unsigned long long generation;
    unsigned long long stamp;
    unsigned long long serial;
    const CarcerMovableEntry *cell;
    unsigned int marks;
    unsigned int states;
    CliLongLeavesFile leaves;
} CliLongKept;

// The walk that goes on. `written` is the stamp of the mark that it is for, and `stamp` the one that its branch gets.
// `serial` is the open text that it reads, or 0 for the file. `from` is then the byte of the last mark. The cell of the
// file has the `read_size` bytes from the byte `read_at`, and `read_ends` is 1 where the file ends with them. `starts`
// is the index of the file as the walk goes, and the open of the file takes it.
//
// Then its cells, its marks, the file of its leaves, and the parts of the round that goes on. `round` is the most parts
// of the next round, 0 for one a lane. `asked` counts the parts since the worker asked whether the walk is due.
//
// Last, the news of a text, and its pass of the pool. `due` is 0 where a job found no walk to go on with. `why` tells
// what a walk with no end did not get
typedef struct
{
    char path[PATH_MAX_LEN];
    char full[PATH_MAX_LEN];
    unsigned long long generation;
    unsigned long long written;
    unsigned long long stamp;
    unsigned long long serial;
    unsigned long long from;
    unsigned long long read_at;
    unsigned long long read_size;
    int read_ends;
    FilePageStarts starts;
    CliTreeWalk *cells;
    CliLongMarks marks;
    CliLongLeavesFile leaves;
    CliLongPart part[CLI_LONG_ROUND];
    unsigned int round;
    unsigned int asked;
    CliPagesNews news;
    PlatformPoolPass pass;
    int due;
    SymbolsUnread why;
} CliLongWalk;

// The files that the worker walked. It alone changes a place, in a job of the tree. A search reads one in such a job
static CliLongKept s_long_kept[CLI_LONG_KEPT];

// the path in the tree of the file whose mark the worker took, empty for none. Only a job of the tree reads or writes
// it
static char s_long_walks[PATH_MAX_LEN];

// 1 where the caller is to push the job of the worker, which does not go on
static int cli_long_taken(void)
{
    embed_u32 resting = 0u;
    return embed_atomic_u32_swap_if(
        &(EmbedAtomicU32SwapIfCfg){.word = &s_long_going, .expected = &resting, .value = 1u});
}

static void cli_long_mark_job(void *context)
{
    // Explicit cast reads the context as the mark that the job puts
    CliLongMarked *const mark = (CliLongMarked *)context;
    const unsigned int file =
        cli_tree_goes_on(mark->generation)
            ? EMBED_CALL(cli_symbols_tree_path.branch_exists, CliSymbolsTreePathCfg, .path = mark->path, .folder = 0)
            : BRANCHES_MAX;
    if (file == BRANCHES_MAX)
    {
        return;
    }
    CliTreeBranch branch;
    EMBED_CALL(cli_symbols_tree_at.branch_read, CliSymbolsTreeAtCfg, .file = file, .branch_out = &branch);
    branch.seen = 1;
    if (mark->again || (branch.awaited != mark->written))
    {
        branch.awaited = mark->written;
        branch.awaits = 1;
        mark->push = cli_long_taken();
    }
    EMBED_CALL(cli_symbols_tree_at.branch_write, CliSymbolsTreeAtCfg, .file = file, .branch = &branch);
}

// the next marked branch taken, or the worker marked as at rest where none is
static void cli_long_take_job(void *context)
{
    // Explicit cast reads the context as the walk that the job fills
    CliLongWalk *const taken = (CliLongWalk *)context;
    const unsigned int file = cli_tree_awaiting(&taken->generation);
    taken->due = (file != BRANCHES_MAX);
    s_long_walks[0] = '\0';
    if (!taken->due)
    {
        EMBED_ATOMIC_STORE(&s_long_going, 0u);
        return;
    }
    CliTreeBranch branch;
    EMBED_CALL(cli_symbols_tree_at.branch_read, CliSymbolsTreeAtCfg, .file = file, .branch_out = &branch);
    EMBED_CALL(cli_symbols_tree_branch_path.branch_path_read, CliSymbolsTreeBranchPathCfg, .branch = &branch,
               .path_out = taken->path);
    (void)cellul.copy(&(CatenaFinitaCfg){.dst = s_long_walks, .src = taken->path, .cap = PATH_MAX_LEN});
    taken->written = branch.awaited;
    branch.awaits = 0;
    EMBED_CALL(cli_symbols_tree_at.branch_write, CliSymbolsTreeAtCfg, .file = file, .branch = &branch);
}

// The place of the branch of `walk`, read into `branch`, or BRANCHES_MAX where the walk is not due any more. A walk of
// a file ends where the tree saw a newer one, and the walk of an open text goes on. The caller runs in a job of the
// tree
static unsigned int cli_long_branch(const CliLongWalk *walk, CliTreeBranch *branch)
{
    const unsigned int file = cli_tree_goes_on(walk->generation) ? EMBED_CALL(cli_symbols_tree_path.branch_get,
                                                                              CliSymbolsTreePathCfg, .path = walk->path)
                                                                 : BRANCHES_MAX;
    if (file == BRANCHES_MAX)
    {
        return BRANCHES_MAX;
    }
    EMBED_CALL(cli_symbols_tree_at.branch_read, CliSymbolsTreeAtCfg, .file = file, .branch_out = branch);
    return ((walk->serial != 0ULL) || (branch->awaited == walk->written)) ? file : BRANCHES_MAX;
}

static void cli_long_due_job(void *context)
{
    // Explicit cast reads the context as the walk that the job asks for
    CliLongWalk *const walk = (CliLongWalk *)context;
    CliTreeBranch branch;
    walk->due = (cli_long_branch(walk, &branch) != BRANCHES_MAX);
}

// The stamp of `walk` put in its branch, with its declarations where it has cells. A mark that waits for another stamp
// stays, as the file is then not the one of the text. `due` is 0 where the branch did not get them
static void cli_long_joined_job(void *context)
{
    // Explicit cast reads the context as the walk that ended
    CliLongWalk *const walk = (CliLongWalk *)context;
    CliTreeBranch branch;
    unsigned int file = cli_long_branch(walk, &branch);
    walk->due = (file != BRANCHES_MAX) &&
                ((walk->cells == EMBED_NULL) || cli_tree_walk_joined(walk->path, walk->stamp, walk->cells));
    walk->why = (!walk->due && (file != BRANCHES_MAX)) ? SYMBOLS_UNREAD_ROOM : walk->why;
    if (!walk->due)
    {
        return;
    }
    EMBED_CALL(cli_symbols_tree_at.branch_read, CliSymbolsTreeAtCfg, .file = file, .branch_out = &branch);
    branch.written = walk->stamp;
    if (!branch.awaits || (branch.awaited == walk->stamp))
    {
        branch.awaited = walk->stamp;
        branch.awaits = 0;
    }
    EMBED_CALL(cli_symbols_tree_at.branch_write, CliSymbolsTreeAtCfg, .file = file, .branch = &branch);
}

// the mark of a file whose read failed gone, and the next walk of the tree then marks the branch again
static void cli_long_unread_job(void *context)
{
    // Explicit cast reads the context as the walk that ended
    const CliLongWalk *const walk = (const CliLongWalk *)context;
    CliTreeBranch branch;
    const unsigned int file = cli_long_branch(walk, &branch);
    if (file != BRANCHES_MAX)
    {
        branch.awaited = 0ULL;
        EMBED_CALL(cli_symbols_tree_at.branch_write, CliSymbolsTreeAtCfg, .file = file, .branch = &branch);
    }
}

// A branch copied into the cells of the worker's walk. `names` is the byte of the branch where its names begin, and
// `copied` is 1 where the cells have it
typedef struct
{
    CliLongWalk *walk;
    unsigned int names;
    int copied;
} CliLongCopy;

// the least room of `first` times a power of two for `count` items. The cells of a walk grow by those steps
static unsigned int cli_long_room(unsigned int first, unsigned int count)
{
    unsigned int room = first;
    while (room <= count)
    {
        room *= 2u;
    }
    return room;
}

static void cli_long_copy_job(void *context)
{
    // Explicit cast reads the context as the copy that the job makes
    CliLongCopy *const copied = (CliLongCopy *)context;
    CliTreeWalk *const cells = copied->walk->cells;
    CliTreeBranch branch;
    if (cli_long_branch(copied->walk, &branch) == BRANCHES_MAX)
    {
        return;
    }
    // the declarations, the path with its NUL, and then the names
    const unsigned long long path =
        cellul.len(&(CatenaFinitaCfg){.src = copied->walk->path, .cap = PATH_MAX_LEN}) + 1ULL;
    copied->names = branch.path + (unsigned int)path;
    const unsigned int names = branch.bytes - copied->names;
    cells->symbol_capacity = cli_long_room(CLI_SYMBOLS_LARGEST / 4u, branch.count);
    cells->text_capacity = cli_long_room(CLI_SYMBOLS_LARGEST, names);
    cells->read_symbols = g_platform_guard->temporary_buf_alloc(
        (unsigned long long)cells->symbol_capacity * EMBED_SIZEOF(CliDeclaration), g_code_owner);
    cells->read_text = g_platform_guard->temporary_buf_alloc(cells->text_capacity, g_code_owner);
    if ((cells->read_symbols == EMBED_NULL) || (cells->read_text == EMBED_NULL))
    {
        return;
    }
    cells->read_count = branch.count;
    cells->read_used = names;
    copied->copied =
        ((branch.count == 0u) ||
         g_platform_guard->movable_buf_read(&(CarcerMovableCfg){
             .cell = branch.cell, .offset = 0u, .dst = cells->read_symbols, .bytes = branch.path})) &&
        ((names == 0u) || g_platform_guard->movable_buf_read(&(CarcerMovableCfg){
                              .cell = branch.cell, .offset = copied->names, .dst = cells->read_text, .bytes = names}));
}

// a place, and what it gets, EMBED_NULL for nothing
typedef struct
{
    CliLongKept *place;
    CliLongKept *next;
} CliLongKeeping;

static void cli_long_kept_job(void *context)
{
    // Explicit cast reads the context as the place that the job changes
    const CliLongKeeping *const keeping = (const CliLongKeeping *)context;
    CliLongKept *const kept = keeping->place;
    (void)g_platform_guard->movable_buf_release(kept->cell, g_code_owner);
    if (keeping->next == EMBED_NULL)
    {
        cli_long_leaves_ended(&kept->leaves);
        memor.set(&(MemoriaCfg){.dst = kept, .val = 0, .bytes = EMBED_SIZEOF(*kept)});
        return;
    }
    // the walk of an edit made no file of leaves. The marks of the parts that it did not walk still count in the old
    // one
    CliLongLeavesFile *const leaves = &keeping->next->leaves;
    const int same =
        kept->used &&
        cellul.eq(&(CatenaFinitaCfg){.src = kept->path, .other = keeping->next->path, .cap = PATH_MAX_LEN});
    if (!leaves->begun && same)
    {
        memor.cpy(&(MemoriaCfg){.dst = leaves, .src = &kept->leaves, .bytes = EMBED_SIZEOF(*leaves)});
    }
    else
    {
        cli_long_leaves_ended(&kept->leaves);
    }
    memor.cpy(&(MemoriaCfg){.dst = kept, .src = keeping->next, .bytes = EMBED_SIZEOF(*kept)});
}

// the marks of `kept` given back, with its leaves and its place
static void cli_long_kept_released(CliLongKept *kept)
{
    CliLongKeeping keeping = {kept, EMBED_NULL};
    cli_tree_run(cli_long_kept_job, &keeping);
}

// the file of the tree at `path`, or at the whole path `full` where `path` is EMBED_NULL, or EMBED_NULL
static CliLongKept *cli_long_kept_at(const char *path, const char *full)
{
    for (unsigned int at = 0u; at < CLI_LONG_KEPT; at += 1u)
    {
        CliLongKept *const kept = &s_long_kept[at];
        if (kept->used && !cli_tree_goes_on(kept->generation))
        {
            cli_long_kept_released(kept);
        }
        if (kept->used && cellul.eq(&(CatenaFinitaCfg){.src = (path != EMBED_NULL) ? kept->path : kept->full,
                                                       .other = (path != EMBED_NULL) ? path : full,
                                                       .cap = PATH_MAX_LEN}))
        {
            return kept;
        }
    }
    return EMBED_NULL;
}

// The marks of `walk` stored, for the edits that come. A file that finds no place gets a whole walk at its next edit.
// A file that no open text has gives its place first
static void cli_long_kept_put(CliLongWalk *walk)
{
    CliLongKept *kept = cli_long_kept_at(walk->path, EMBED_NULL);
    for (unsigned int at = 0u; (kept == EMBED_NULL) && (at < (2u * CLI_LONG_KEPT)); at += 1u)
    {
        CliLongKept *const place = &s_long_kept[at % CLI_LONG_KEPT];
        kept = (!place->used || ((at >= CLI_LONG_KEPT) && (place->serial == 0ULL))) ? place : EMBED_NULL;
    }
    if (kept == EMBED_NULL)
    {
        return;
    }
    const embed_word marks = (embed_word)walk->marks.count * EMBED_SIZEOF(CliLongMark);
    CliLongKept next = {.used = 1,
                        .generation = walk->generation,
                        .stamp = walk->stamp,
                        .serial = walk->serial,
                        .marks = walk->marks.count,
                        .states = walk->marks.used};
    next.cell = g_platform_guard->movable_buf_alloc(marks + walk->marks.used, g_code_owner);
    if (next.cell == EMBED_NULL)
    {
        cli_long_kept_released(kept);
        return;
    }
    (void)g_platform_guard->movable_buf_write(
        &(CarcerMovableCfg){.cell = next.cell, .src = walk->marks.mark, .bytes = marks});
    (void)g_platform_guard->movable_buf_write(
        &(CarcerMovableCfg){.cell = next.cell, .offset = marks, .src = walk->marks.states, .bytes = walk->marks.used});
    memor.cpy(&(MemoriaCfg){.dst = next.path, .src = walk->path, .bytes = EMBED_SIZEOF(next.path)});
    memor.cpy(&(MemoriaCfg){.dst = next.full, .src = walk->full, .bytes = EMBED_SIZEOF(next.full)});
    memor.cpy(&(MemoriaCfg){.dst = &next.leaves, .src = &walk->leaves, .bytes = EMBED_SIZEOF(next.leaves)});
    CliLongKeeping keeping = {kept, &next};
    cli_tree_run(cli_long_kept_job, &keeping);
    // the place has the file now, and the end of the walk leaves it there
    walk->leaves.begun = 0;
}

// the state of the mark `mark` of `kept` into `state`, sized for CLI_SYMBOLS_STATE
static void cli_long_state_read(const CliLongKept *kept, const CliLongMark *mark, char *state)
{
    const unsigned int rest = kept->states - mark->state;
    (void)g_platform_guard->movable_buf_read(
        &(CarcerMovableCfg){.cell = kept->cell,
                            .offset = ((embed_word)kept->marks * EMBED_SIZEOF(CliLongMark)) + mark->state,
                            .dst = state,
                            .bytes = (rest < CLI_SYMBOLS_STATE) ? rest : CLI_SYMBOLS_STATE});
}

static void cli_long_part_job(void *context)
{
    // Explicit cast reads the context as the part that the job looks for
    CliLongPartRead *const read = (CliLongPartRead *)context;
    const CliLongKept *kept = EMBED_NULL;
    for (unsigned int at = 0u; (kept == EMBED_NULL) && (at < CLI_LONG_KEPT); at += 1u)
    {
        const CliLongKept *const one = &s_long_kept[at];
        const int has = one->used && one->leaves.begun && cli_tree_goes_on(one->generation) &&
                        cellul.eq(&(CatenaFinitaCfg){.src = one->full, .other = read->full, .cap = PATH_MAX_LEN});
        kept = has ? one : EMBED_NULL;
    }
    unsigned int from = 0u;
    unsigned int to = (kept != EMBED_NULL) ? kept->marks : 0u;
    while (from < to)
    {
        const unsigned int middle = from + ((to - from) / 2u);
        CliLongMark mark[2] = {0};
        const int last = (middle + 1u) == kept->marks;
        (void)g_platform_guard->movable_buf_read(
            &(CarcerMovableCfg){.cell = kept->cell,
                                .offset = (embed_word)middle * EMBED_SIZEOF(CliLongMark),
                                .dst = mark,
                                .bytes = (last ? 1u : 2u) * EMBED_SIZEOF(CliLongMark)});
        if (mark[0].line == read->line)
        {
            read->marked = mark[0].bytes != 0ULL;
            read->found = !mark[0].due && (mark[0].leaves.bytes != 0u);
            read->to = last ? 0xffffffffu : mark[1].line;
            read->bytes = mark[0].bytes;
            read->leaves = mark[0].leaves;
            cli_long_state_read(kept, &mark[0], read->entered);
            cli_long_state_read(kept, last ? &mark[0] : &mark[1], read->left);
            memor.cpy(&(MemoriaCfg){.dst = read->file, .src = kept->leaves.path, .bytes = PATH_MAX_LEN});
            return;
        }
        from = (mark[0].line < read->line) ? (middle + 1u) : from;
        to = (mark[0].line < read->line) ? to : middle;
    }
}

int cli_long_part_read(CliLongPartRead *read)
{
    read->marked = 0;
    read->found = 0;
    cli_tree_run(cli_long_part_job, read);
    return read->found;
}

// one ask whether the walk of the file at `path` goes on or is due
typedef struct
{
    const char *path;
    int awaited;
} CliLongAwaited;

static void cli_long_awaited_job(void *context)
{
    // Explicit cast reads the context as the ask that the job answers
    CliLongAwaited *const asked = (CliLongAwaited *)context;
    asked->awaited = cellul.eq(&(CatenaFinitaCfg){.src = s_long_walks, .other = asked->path, .cap = PATH_MAX_LEN});
    const unsigned int file =
        EMBED_CALL(cli_symbols_tree_path.branch_exists, CliSymbolsTreePathCfg, .path = asked->path, .folder = 0);
    if (asked->awaited || (file == BRANCHES_MAX))
    {
        return;
    }
    CliTreeBranch branch;
    EMBED_CALL(cli_symbols_tree_at.branch_read, CliSymbolsTreeAtCfg, .file = file, .branch_out = &branch);
    asked->awaited = branch.awaits != 0;
    if (branch.awaits == 1)
    {
        // a caller waits for this file, and the worker takes it before the others
        branch.awaits = 2;
        EMBED_CALL(cli_symbols_tree_at.branch_write, CliSymbolsTreeAtCfg, .file = file, .branch = &branch);
    }
}

void cli_long_waited(const char *path)
{
    CliLongAwaited asked = {path, 1};
    while (cli_long_going())
    {
        cli_tree_run(cli_long_awaited_job, &asked);
        if (!asked.awaited)
        {
            return;
        }
        platform_paused(CLI_LONG_WAIT_MS);
    }
}

// the cells of `walk` made, with room for `marks` marks and `states` bytes of states: 1, or 0 where they cannot be
static int cli_long_cells_made(CliLongWalk *walk, unsigned int marks, unsigned int states)
{
    walk->cells = g_platform_guard->temporary_buf_alloc(EMBED_SIZEOF(*walk->cells), g_code_owner);
    if (walk->cells == EMBED_NULL)
    {
        return 0;
    }
    *walk->cells = (CliTreeWalk){.grows = 1};
    walk->cells->file_bytes = g_platform_guard->temporary_buf_alloc(CLI_SYMBOLS_LARGEST + FILE_SLACK, g_code_owner);
    return (walk->cells->file_bytes != EMBED_NULL) && cli_long_marks_begun(&walk->marks, marks, states);
}

static void cli_long_cells_released(CliLongWalk *walk)
{
    if (walk->cells != EMBED_NULL)
    {
        EMBED_CALL(cli_symbols_walk_released, SymbolsCtx, .walk = walk->cells);
    }
    walk->cells = EMBED_NULL;
    cli_long_marks_released(&walk->marks);
    file_paging_starts_free(&walk->starts);
    // the place of a walk that ended well has the file by now
    cli_long_leaves_ended(&walk->leaves);
}

// The names of `cells` without the ones that no declaration has any more. Each edit leaves some, and this walk over
// them comes once they are most of the cell. 1, or 0 where the pool has no room
static int cli_long_names_packed(CliTreeWalk *cells)
{
    CliDeclaration *const declared = cells->read_symbols;
    char *const names = cells->read_text;
    const unsigned int count = cells->read_count;
    cells->read_symbols = EMBED_NULL;
    cells->read_text = EMBED_NULL;
    cells->symbol_capacity = 0u;
    cells->text_capacity = 0u;
    cells->read_count = 0u;
    cells->read_used = 0u;
    cells->types = 0u;
    for (unsigned int at = 0u; at < count; at += 1u)
    {
        EMBED_CALL(cli_leaf_declare, DeclaredCfg, .context = cells, .name = names + declared[at].name,
                   .length = declared[at].length, .type = names + declared[at].type, .line = declared[at].line);
    }
    g_platform_guard->buf_release(declared, g_code_owner);
    g_platform_guard->buf_release(names, g_code_owner);
    return cells->read_count == count;
}

// The declarations of `cells` counted from the start of their names, which were at the byte `names` of the branch.
// Their types are again the ones that the next declaration shares. The return is the bytes that they use
static unsigned long long cli_long_declared_placed(CliTreeWalk *cells, unsigned int names)
{
    unsigned long long used = 0ULL;
    for (unsigned int at = 0u; at < cells->read_count; at += 1u)
    {
        CliDeclaration *const one = &cells->read_symbols[at];
        // a declaration has mostly the type of the one before it
        const int same = (at != 0u) && ((one->type - names) == one[-1].type);
        one->name -= names;
        one->type -= names;
        used += one->length;
        unsigned int known = 0u;
        while (!same && (known < cells->types) && (cells->type[known] != one->type))
        {
            known += 1u;
        }
        if (!same && (known == cells->types) && (cells->types < (CLI_SYMBOLS_TYPES - 1u)))
        {
            cells->type[cells->types] = one->type;
            cells->types += 1u;
        }
    }
    return used;
}

// The branch of `kept` read into the cells of `walk`, with its marks. An edit of one line comes here for each key, and
// the load is thus a copy of the cells. 1, or 0 where the cells cannot meet them
static int cli_long_loaded(CliLongWalk *walk, const CliLongKept *kept)
{
    if (!cli_long_cells_made(walk, kept->marks, kept->states))
    {
        return 0;
    }
    const embed_word marks = (embed_word)kept->marks * EMBED_SIZEOF(CliLongMark);
    (void)g_platform_guard->movable_buf_read(
        &(CarcerMovableCfg){.cell = kept->cell, .offset = 0u, .dst = walk->marks.mark, .bytes = marks});
    (void)g_platform_guard->movable_buf_read(
        &(CarcerMovableCfg){.cell = kept->cell, .offset = marks, .dst = walk->marks.states, .bytes = kept->states});
    walk->marks.count = kept->marks;
    walk->marks.used = kept->states;
    CliLongCopy copied = {.walk = walk};
    cli_tree_run(cli_long_copy_job, &copied);
    if (!copied.copied)
    {
        return 0;
    }
    const unsigned long long used = cli_long_declared_placed(walk->cells, copied.names);
    return (walk->cells->read_used <= ((2ULL * used) + CLI_LONG_PART)) || cli_long_names_packed(walk->cells);
}

// The news of an open text put in `walk`, which reads that text from here on. The edits can count from the lines that
// the walk has. That is where it reads the text already, or where the list starts from the file that the walk read.
// Else each line of the text is due
static void cli_long_edited(CliLongWalk *walk)
{
    const CliPagesNews *const news = &walk->news;
    if ((walk->serial != news->serial) && (news->base != walk->stamp))
    {
        walk->marks.count = 1u;
        walk->marks.mark[0].due = 1;
        walk->cells->read_count = 0u;
        walk->cells->read_used = 0u;
        walk->cells->types = 0u;
    }
    else
    {
        for (unsigned int at = 0u; at < news->edits.count; at += 1u)
        {
            cli_long_marks_edited(&walk->marks, &news->edits.edit[at]);
            cli_long_declared_edited(walk->cells, &news->edits.edit[at]);
        }
    }
    walk->serial = news->serial;
    walk->stamp = news->file_stamp;
}

// an open text of the file that `walk` reads, with news, taken as what the walk reads
static void cli_long_attached(CliLongWalk *walk)
{
    unsigned long long after = 0ULL;
    while (cli_pages_news_next(&walk->news, after))
    {
        after = walk->news.serial;
        if (!walk->news.closed &&
            cellul.eq(&(CatenaFinitaCfg){.src = walk->news.path, .other = walk->full, .cap = PATH_MAX_LEN}) &&
            cli_pages_news_take(&walk->news))
        {
            cli_long_edited(walk);
            return;
        }
    }
}

// `put` is 1 where a part joined the walk. The walk else gets the reason, and a file of a language with no names has
// none to miss
static int cli_long_put(CliLongWalk *walk, int put)
{
    const int missed = !put && EMBED_CALL(cli_symbols_read_languages_internal.reads_in, CliSymbolsReadLanguagesCtx,
                                          .path = walk->path);
    walk->why = missed ? SYMBOLS_UNREAD_ROOM : walk->why;
    return put;
}

// The `size` bytes of whole lines at `text` colored as the part of the mark `at`, or as the
// start of it. The text ends with them where `ended` is 1. 1, or 0 where the grammar or the cells refused them
static int cli_long_colored(CliLongWalk *walk, unsigned int at, const char *text, unsigned long long size, int ended)
{
    CliTreeWalk *const cells = walk->cells;
    const unsigned int before = cells->read_count;
    const unsigned int from = walk->marks.mark[at].line;
    unsigned int line = from;
    char state[CLI_SYMBOLS_STATE];
    VerbaLinea entered = {state, EMBED_SIZEOF(state), 0ULL};
    mmgr_line_put(&entered, walk->marks.states + walk->marks.mark[at].state);
    (void)mmgr_line_finish(&entered);
    int colored = 1;
    EMBED_CALL(cli_symbols_path_read_languages_internal.declared_in, CliSymbolsPathReadLanguagesCtx, .path = walk->path,
               .text = text, .size = size, .each = cli_leaf_declare, .context = cells, .state = state, .line = &line,
               .more = !ended, .colored = &colored);
    (void)EMBED_ATOMIC_ADD_64(&s_long_bytes, size);
    walk->asked += 1u;
    const unsigned int to = ended ? 0xffffffffu : line;
    return cli_long_put(walk, colored && cli_long_declared_joined(cells, before, from, to) &&
                                  cli_long_marks_walked(&walk->marks, at, to, ended, state, size, EMBED_NULL));
}

// The lines of the mark `at` up to the line `to`, with no color for them. That is one line longer than a read, or none
// at the end of the text. 1, or 0 where the cells refused the mark
static int cli_long_passed(CliLongWalk *walk, unsigned int at, unsigned int to, int ended)
{
    const unsigned int last = ended ? 0xffffffffu : to;
    char state[CLI_SYMBOLS_STATE];
    VerbaLinea entered = {state, EMBED_SIZEOF(state), 0ULL};
    mmgr_line_put(&entered, walk->marks.states + walk->marks.mark[at].state);
    (void)mmgr_line_finish(&entered);
    return cli_long_declared_joined(walk->cells, walk->cells->read_count, walk->marks.mark[at].line, last) &&
           cli_long_marks_walked(&walk->marks, at, to, ended, state, CLI_LONG_PART, EMBED_NULL);
}

// the cell of the file read again from the byte of the last mark: 1, or 0 where the file does not read
static int cli_long_file_read(CliLongWalk *walk)
{
    walk->read_at = walk->from;
    walk->read_size = 0ULL;
    const int read =
        EMBED_CALL(path_from_internal.file_read_at, PathFromCtx, .path = walk->full, .from = walk->from,
                   .bytes_bytes = walk->cells->file_bytes, .count_u64 = CLI_SYMBOLS_LARGEST, .got = &walk->read_size);
    walk->read_ends = walk->read_size < CLI_SYMBOLS_LARGEST;
    walk->why = read ? walk->why : SYMBOLS_UNREAD_FILE;
    return read;
}

// the next `size` bytes of the file behind the walk, with their lines in the index of the file
static void cli_long_file_passed(CliLongWalk *walk, unsigned long long size)
{
    file_paging_starts_read(&walk->starts, walk->cells->file_bytes + (walk->from - walk->read_at), size);
    walk->from += size;
}

// The colored part `part` joined to `walk` as the start of the part of the mark `at`, with its lines in the index of
// the file. 1, or 0 where the cells refused it
static int cli_long_part_joined(CliLongWalk *walk, unsigned int at, const CliLongPart *part)
{
    CliTreeWalk *const cells = walk->cells;
    const unsigned int before = cells->read_count;
    const unsigned int from = walk->marks.mark[at].line;
    const unsigned int to = part->ended ? 0xffffffffu : (from + part->lines);
    const CliTreeWalk *const read = part->cells;
    for (unsigned int one = 0u; part->colored && (one < read->read_count); one += 1u)
    {
        const CliDeclaration *const declared = &read->read_symbols[one];
        EMBED_CALL(cli_leaf_declare, DeclaredCfg, .context = cells, .name = read->read_text + declared->name,
                   .length = declared->length, .type = read->read_text + declared->type, .line = from + declared->line);
    }
    cli_long_file_passed(walk, part->size);
    // a part whose leaves the disk refused keeps none, and a search colors it
    CliLongLeaves leaves = part->leaves;
    if (leaves.bytes != 0u)
    {
        (void)cli_long_leaves_put(&walk->leaves, part->packed, &leaves);
    }
    return cli_long_put(walk,
                        part->colored && cli_long_declared_joined(cells, before, from, to) &&
                            cli_long_marks_walked(&walk->marks, at, to, part->ended, part->left, part->size, &leaves));
}

// The parts of the next round, from the `rest` bytes at `text` and the state of the mark `at`. The return is their
// count, 0 where no line ends in the bytes. A mark in another state than `root` gives one part. The start of a next
// part would there be a wrong guess
static unsigned int cli_long_round_cut(CliLongWalk *walk, unsigned int at, const char *text, unsigned long long rest)
{
    const char *const state = walk->marks.states + walk->marks.mark[at].state;
    const int root = cellul.eq(&(CatenaFinitaCfg){.src = state, .other = "root", .cap = CLI_SYMBOLS_STATE});
    const unsigned int most = !root ? 1u : ((walk->round != 0u) ? walk->round : cli_long_lanes());
    unsigned int count = 0u;
    unsigned long long used = 0ULL;
    // the last bytes of a read that is not the end of the file belong to the next read
    while ((count < most) &&
           ((count == 0u) || (walk->read_ends ? (used < rest) : ((rest - used) >= (2ULL * CLI_LONG_PART)))))
    {
        const unsigned long long cut = cli_long_cut(text + used, rest - used, walk->read_ends);
        if (cut == 0ULL)
        {
            break;
        }
        CliLongPart *const part = &walk->part[count];
        part->path = walk->path;
        part->text = text + used;
        part->size = cut;
        part->ended = walk->read_ends && (cut == (rest - used)) && (text[used + cut - 1ULL] != '\n');
        part->cells = EMBED_NULL;
        part->packed = EMBED_NULL;
        part->leaves = (CliLongLeaves){0};
        (void)cellul.copy(
            &(CatenaFinitaCfg){.dst = part->entered, .src = (count == 0u) ? state : "root", .cap = CLI_SYMBOLS_STATE});
        used += cut;
        count += 1u;
    }
    return count;
}

// The `count` parts of the round colored, and joined up to the first that started in another state than the part before
// it left. 1, or 0 where the grammar or the cells refused one
static int cli_long_round_walked(CliLongWalk *walk, unsigned int count)
{
    cli_long_lanes_colored(walk->part, count);
    int joined = 1;
    int missed = 0;
    for (unsigned int one = 0u; one < count; one += 1u)
    {
        const CliLongPart *const part = &walk->part[one];
        (void)EMBED_ATOMIC_ADD_64(&s_long_bytes, part->size);
        const unsigned int at = cli_long_marks_due(&walk->marks);
        missed =
            missed || (joined && !cellul.eq(&(CatenaFinitaCfg){.src = walk->marks.states + walk->marks.mark[at].state,
                                                               .other = part->entered,
                                                               .cap = CLI_SYMBOLS_STATE}));
        joined = (joined && !missed) ? cli_long_part_joined(walk, at, part) : joined;
    }
    walk->asked += count;
    // a round of the most parts stays one, and a round after a miss is of one part and doubles again
    walk->round = missed ? 1u : ((count > (CLI_LONG_ROUND / 2u)) ? CLI_LONG_ROUND : (2u * count));
    cli_long_lanes_released(walk->part, count);
    return joined;
}

// The start of the part of the last mark walked from the file. A line longer than a read has no declaration that a
// reader could show. The walk passes over it, and the next line starts in the state that it started in
static int cli_long_file_walked(CliLongWalk *walk, unsigned int at)
{
    // one read has many parts, and the next read begins where less than one of them stays
    unsigned long long rest = (walk->read_at + walk->read_size) - walk->from;
    if (!walk->read_ends && (rest < (2ULL * CLI_LONG_PART)))
    {
        if (!cli_long_file_read(walk))
        {
            return 0;
        }
        rest = walk->read_size;
    }
    // the code reads the file's bytes as its text
    const char *const text = (const char *)walk->cells->file_bytes + (walk->from - walk->read_at);
    const unsigned int count = cli_long_round_cut(walk, at, text, rest);
    if (count != 0u)
    {
        return cli_long_round_walked(walk, count);
    }
    walk->asked += 1u;
    const unsigned char *newline = EMBED_NULL;
    while (newline == EMBED_NULL)
    {
        cli_long_file_passed(walk, rest);
        if (walk->read_ends || !cli_long_file_read(walk))
        {
            return walk->read_ends && cli_long_passed(walk, at, 0u, 1);
        }
        rest = walk->read_size;
        newline = memor.chr(&(MemoriaCfg){.src = walk->cells->file_bytes, .val = '\n', .bytes = rest});
    }
    cli_long_file_passed(walk, (unsigned long long)(newline - walk->cells->file_bytes) + 1ULL);
    return cli_long_passed(walk, at, walk->marks.mark[at].line + 1u, 0);
}

// The start of the part of the mark `at` walked from the open text, or the edits that came since put in the walk.
// 1, 0 where the text or the cells gave no lines, and -1 where the pool refused a pass
static int cli_long_text_walked(CliLongWalk *walk, unsigned int at)
{
    const unsigned int next = at + 1u;
    CliPagesFollowRead read = {.serial = walk->serial,
                               .from = walk->marks.mark[at].line,
                               .to = (next < walk->marks.count) ? walk->marks.mark[next].line : 0xffffffffULL,
                               .text = (char *)walk->cells->file_bytes,
                               .capacity = CLI_SYMBOLS_LARGEST,
                               .enough = 2ULL * CLI_LONG_PART};
    switch (cli_pages_follow_read(&read))
    {
    case CLI_PAGES_FOLLOW_EDITED:
        walk->news.serial = walk->serial;
        if (!cli_pages_news_take(&walk->news) || walk->news.closed)
        {
            return 0;
        }
        cli_long_edited(walk);
        return 1;
    case CLI_PAGES_FOLLOW_INDEXES: {
        unsigned long long lines = 0ULL;
        platform_pool_pass_left(&walk->pass);
        (void)EMBED_CALL(cli_pages_whole, CliPagesCfg, .key = read.key, .lines = &lines);
        return platform_pool_pass_entered(&walk->pass) ? 1 : -1;
    }
    case CLI_PAGES_FOLLOW_READ:
        break;
    default:
        return 0;
    }
    // the lines of a text that the tree reads are below 2^32
    const unsigned int to = (unsigned int)(read.from + read.lines);
    if (read.size == 0ULL)
    {
        return cli_long_passed(walk, at, to, read.ended);
    }
    const int reached = read.ended || ((read.from + read.lines) >= read.to);
    const unsigned long long cut = cli_long_cut(read.text, read.size, reached);
    return cli_long_colored(walk, at, read.text, cut,
                            read.ended && (cut == read.size) && (read.text[cut - 1ULL] != '\n'));
}

// Each part of `walk` that is due walked. 1 where none is due any more, 0 where the walk is not due or a read failed,
// and -1 where the pool refused a pass
static int cli_long_parts_walked(CliLongWalk *walk)
{
    walk->asked = 0u;
    for (;;)
    {
        if ((walk->serial == 0ULL) && (EMBED_ATOMIC_LOAD(&s_long_news) != 0u))
        {
            cli_long_attached(walk);
        }
        const unsigned int at = cli_long_marks_due(&walk->marks);
        if (at == walk->marks.count)
        {
            return 1;
        }
        const int walked = (walk->serial != 0ULL) ? cli_long_text_walked(walk, at) : cli_long_file_walked(walk, at);
        if (walked != 1)
        {
            return walked;
        }
        if (walk->asked >= CLI_LONG_ASKS)
        {
            walk->asked = 0u;
            platform_pool_pass_left(&walk->pass);
            if (!platform_pool_pass_entered(&walk->pass))
            {
                return -1;
            }
            cli_tree_run(cli_long_due_job, walk);
            if (!walk->due)
            {
                return 0;
            }
        }
    }
}

// The branch of `walk` let go: its marks go, and its file gets the mark for a whole walk. The open text that it
// followed is not open any more, or did not read
static void cli_long_dropped(const CliLongWalk *walk)
{
    CliLongKept *const kept = cli_long_kept_at(walk->path, EMBED_NULL);
    if (kept != EMBED_NULL)
    {
        cli_long_kept_released(kept);
    }
    CliLongMarked mark = {walk->path, cli_long_stamp(walk->full), walk->generation, 1, 0};
    cli_tree_run(cli_long_mark_job, &mark);
}

// The parts of `walk` that are due walked, and its branch put in the tree with its marks stored. 0 where the pool
// refused a pass
static int cli_long_walked(CliLongWalk *walk, int made)
{
    walk->why = made ? SYMBOLS_READ : SYMBOLS_UNREAD_ROOM;
    const int walked = made ? cli_long_parts_walked(walk) : 0;
    if (walked < 0)
    {
        return 0;
    }
    walk->due = walked;
    if (walked)
    {
        cli_tree_run(cli_long_joined_job, walk);
    }
    // a file that changed under the walk has another stamp, and no open finds the index of the old one
    if (walked && (walk->serial == 0ULL) && walk->starts.known && (walk->stamp == cli_long_stamp(walk->full)))
    {
        cli_pages_starts_walked(walk->full, walk->stamp, &walk->starts);
    }
    if (walk->due)
    {
        cli_long_kept_put(walk);
    }
    else if (walk->serial != 0ULL)
    {
        cli_long_dropped(walk);
    }
    else
    {
        cli_tree_run(cli_long_unread_job, walk);
    }
    cli_long_cells_released(walk);
    // a walk that a newer one replaces tells nothing, and neither does one of a file that is not there any more
    if (walk->due || (walk->why != SYMBOLS_READ))
    {
        cli_tree_unread(walk->path, (cli_long_stamp(walk->full) != 0ULL) ? walk->why : SYMBOLS_READ, walk->generation);
    }
    return 1;
}

// `kept` as the walk that goes on, with no cell
static void cli_long_begun(CliLongWalk *walk, const CliLongKept *kept)
{
    memor.cpy(&(MemoriaCfg){.dst = walk->path, .src = kept->path, .bytes = EMBED_SIZEOF(walk->path)});
    memor.cpy(&(MemoriaCfg){.dst = walk->full, .src = kept->full, .bytes = EMBED_SIZEOF(walk->full)});
    walk->generation = kept->generation;
    walk->written = kept->stamp;
    walk->stamp = kept->stamp;
    walk->serial = kept->serial;
    walk->cells = EMBED_NULL;
    walk->marks = (CliLongMarks){0};
}

// The stamp of the file of an open text, or of one that closed, put in the branch of `kept`. No line changed
static void cli_long_stamped(CliLongWalk *walk, CliLongKept *kept, unsigned long long serial)
{
    cli_long_begun(walk, kept);
    walk->serial = walk->news.serial;
    walk->stamp = walk->news.file_stamp;
    cli_tree_run(cli_long_joined_job, walk);
    kept->stamp = walk->stamp;
    kept->serial = serial;
}

// The news of the closed text in `walk->news`. Its branch stays where it has each line of the file, and else the file
// gets a whole walk
static void cli_long_closed(CliLongWalk *walk)
{
    CliLongKept *kept = EMBED_NULL;
    for (unsigned int at = 0u; at < CLI_LONG_KEPT; at += 1u)
    {
        const int followed = s_long_kept[at].used && (s_long_kept[at].serial == walk->news.serial);
        kept = followed ? &s_long_kept[at] : kept;
    }
    if (!cli_pages_news_take(&walk->news) || (kept == EMBED_NULL))
    {
        return;
    }
    // a file that another program changed since is not the one that the text had
    if (walk->news.clean && (walk->news.edits.count == 0u) && (walk->news.file_stamp == cli_long_stamp(kept->full)))
    {
        cli_long_stamped(walk, kept, 0ULL);
        return;
    }
    cli_long_begun(walk, kept);
    cli_long_dropped(walk);
}

// How many times in a row the worker gave an open text its time to tell. The worker alone counts, and the news of a
// text ends the row
static unsigned int s_long_tells;

// The news of each text put in the branch that follows it. 0 where the pool refused a pass
static int cli_long_news_read(CliLongWalk *walk)
{
    unsigned long long after = 0ULL;
    EMBED_ATOMIC_STORE(&s_long_news, 0u);
    while (cli_pages_news_next(&walk->news, after))
    {
        after = walk->news.serial;
        CliLongKept *const kept = walk->news.closed ? EMBED_NULL : cli_long_kept_at(EMBED_NULL, walk->news.path);
        if (walk->news.closed)
        {
            cli_long_closed(walk);
        }
        else if (kept == EMBED_NULL)
        {
            cli_pages_news_settled(walk->news.serial);
        }
        else if (cli_pages_news_take(&walk->news) && !walk->news.closed)
        {
            s_long_tells = 0u;
            const int follows = (kept->serial == walk->news.serial) || (kept->stamp == walk->news.base);
            if (follows && (walk->news.edits.count == 0u))
            {
                cli_long_stamped(walk, kept, walk->news.serial);
                continue;
            }
            cli_long_begun(walk, kept);
            // where the watch saw the change first, the branch has the stamp of the text already, and it still loads
            walk->serial = walk->news.serial;
            const int made = cli_long_loaded(walk, kept);
            walk->serial = kept->serial;
            if (made)
            {
                cli_long_edited(walk);
            }
            // a walk that did not load must not leave the branch behind the text
            walk->serial = walk->news.serial;
            if (!cli_long_walked(walk, made))
            {
                return 0;
            }
        }
    }
    return 1;
}

// Whether the mark of `walk` waits for the open text of its file. The mark is then in the tree again. The worker reads
// the news of the texts before it takes that mark. -1 where the pool refused a pass
static int cli_long_text_awaited(CliLongWalk *walk)
{
    if ((s_long_tells >= CLI_LONG_TELLS) || !cli_pages_opened(walk->full))
    {
        s_long_tells = 0u;
        return 0;
    }
    s_long_tells += 1u;
    platform_pool_pass_left(&walk->pass);
    platform_paused(CLI_LONG_TELL_MS);
    if (!platform_pool_pass_entered(&walk->pass))
    {
        return -1;
    }
    CliLongMarked mark = {walk->path, cli_long_stamp(walk->full), walk->generation, 1, 0};
    cli_tree_run(cli_long_mark_job, &mark);
    return 1;
}

// The file of the mark that `walk` took walked, where its branch does not have it. An open text can give a file its
// stamp before the tree sees that file. 0 where the pool refused a pass
static int cli_long_marked_walked(CliLongWalk *walk)
{
    const CliLongKept *const kept = cli_long_kept_at(walk->path, EMBED_NULL);
    cli_tree_full(walk->path, walk->full);
    if ((kept != EMBED_NULL) && ((kept->stamp == walk->written) || (kept->stamp == cli_long_stamp(walk->full))))
    {
        s_long_tells = 0u;
        return 1;
    }
    const int awaited = (kept != EMBED_NULL) ? cli_long_text_awaited(walk) : 0;
    if (awaited != 0)
    {
        return awaited > 0;
    }
    walk->stamp = walk->written;
    walk->serial = 0ULL;
    walk->from = 0ULL;
    walk->read_at = 0ULL;
    walk->read_size = 0ULL;
    walk->read_ends = 0;
    walk->round = 0u;
    walk->cells = EMBED_NULL;
    walk->marks = (CliLongMarks){0};
    // a walk with no room for the index goes on, and the open of the file then reads it
    (void)file_paging_starts_begun(&walk->starts, g_code_owner);
    // a walk that the disk gives no file goes on too, and keeps no leaves
    (void)cli_long_leaves_begun(&walk->leaves);
    return cli_long_walked(walk, cli_long_cells_made(walk, 0u, 0u));
}

// The job of the worker: the news of the texts and then each marked branch, to the last of them. The worker stays for
// the next push. Where the pool refuses a pass, the process ends
static int cli_long_ran(void *job)
{
    // Explicit cast reads the job as the walk that the worker fills
    CliLongWalk *const walk = (CliLongWalk *)job;
    if (!platform_pool_pass_entered(&walk->pass))
    {
        EMBED_ATOMIC_STORE(&s_long_going, 0u);
        return 0;
    }
    for (;;)
    {
        if (!cli_long_news_read(walk))
        {
            break;
        }
        cli_tree_run(cli_long_take_job, walk);
        // news that came after the look finds the worker at rest, or this worker takes the job again
        if (!walk->due && ((EMBED_ATOMIC_LOAD(&s_long_news) == 0u) || !cli_long_taken()))
        {
            platform_pool_pass_left(&walk->pass);
            return 1;
        }
        if (walk->due && !cli_long_marked_walked(walk))
        {
            break;
        }
    }
    EMBED_ATOMIC_STORE(&s_long_going, 0u);
    return 0;
}

// One job at a time goes to the worker. The other place of the ring is for a job that a mark pushes as the last one
// ends
#define CLI_LONG_SHIFT 1u
static EmbedTicketRingSlot s_long_jobs[1u << CLI_LONG_SHIFT];
static JobWorkers s_long_worker = JOB_WORKERS_INIT(cli_long_ran, s_long_jobs, CLI_LONG_SHIFT);
static CliLongWalk s_long_walk;

void cli_long_marked(const char *path, unsigned long long written, unsigned long long generation)
{
    CliLongMarked mark = {path, written, generation, 0, 0};
    if (job_workers_started(&s_long_worker, 1u) == 0u)
    {
        return;
    }
    EMBED_ATOMIC_STORE(&s_long_started, 1u);
    cli_tree_run(cli_long_mark_job, &mark);
    if (mark.push)
    {
        (void)job_workers_push(&s_long_worker, &s_long_walk);
    }
}

void cli_long_told(void)
{
    EMBED_ATOMIC_STORE(&s_long_news, 1u);
    EMBED_ATOMIC_ORDERED();
    // a tree with no long file has no branch that follows a text
    if ((EMBED_ATOMIC_LOAD(&s_long_started) != 0u) && cli_long_taken())
    {
        (void)job_workers_push(&s_long_worker, &s_long_walk);
    }
}

unsigned long long cli_long_stamp(const char *full)
{
    unsigned long long size = 0ULL;
    unsigned long long written = 0ULL;
    return EMBED_CALL(path_size_internal.file_stamp, PathSizeCtx, .path = full, .size_pointer = &size,
                      .changed = &written)
               ? EMBED_CALL(cli_branch_stamp, SymbolsCtx, .size = size, .written = written)
               : 0ULL;
}

unsigned long long cli_long_bytes(void)
{
    return EMBED_ATOMIC_LOAD(&s_long_bytes);
}

int cli_long_going(void)
{
    return EMBED_ATOMIC_LOAD(&s_long_going) != 0u;
}

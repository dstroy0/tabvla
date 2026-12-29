// tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
// SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
// symbols_long.c: the walk of the long files of the tree, on a worker of its own.
//
// The mark of a file is in its branch, and thus the tree is the queue. It has a place for each file that it can name,
// and no caller waits for room. The worker takes the next marked branch until none has a mark.
//
// It walks a file once, a part at a time, and keeps the marks of the parts (symbols_long_marks.h). Between some parts
// it lets its pass of the pool go. It also asks the tree whether the walk is still due.
//
// An open text of the file lists its edits (pages_follow.h). The worker takes the list, moves the marks and the
// declarations after each edit, and walks the parts of the edits alone. It reads their lines from the text. A save
// changes no line. Thus the branch gets the stamp of the new file, and no walk begins
#include "symbols_long.h"
#include "base/job_ring/job_workers.h"
#include "platform/platform.h"
#include "../editor/pages.h"
#include "symbols_branch.h"
#include "symbols_long_marks.h"

// the long files whose marks stay between two walks
#define CLI_LONG_KEPT 64u

// the parts between two asks whether the walk is still due
#define CLI_LONG_ASKS 16u

// The watch can see a change of a file before the open text of it does. The worker then gives the text this long to
// tell its new lines, and walks the whole file where it tells none
#define CLI_LONG_TELL_MS 10u
#define CLI_LONG_TELLS 25u

// 1 from the push of the worker's job to the end of that job
static embed_atomic_u32 s_long_going;

// 1 where a text has news since the worker looked last
static embed_atomic_u32 s_long_news;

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
// marks, and then their states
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
} CliLongKept;

// The walk that goes on. `written` is the stamp of the mark that it is for, and `stamp` the one that its branch gets.
// `serial` is the open text that it reads, or 0 for the file. `from` is then the byte of the last mark.
//
// Then its cells, its marks, the last news of a text, and its pass of the pool. `due` is 0 where a job found no walk
// to go on with
typedef struct
{
    char path[PATH_MAX_LEN];
    char full[PATH_MAX_LEN];
    unsigned long long generation;
    unsigned long long written;
    unsigned long long stamp;
    unsigned long long serial;
    unsigned long long from;
    CliTreeWalk *cells;
    CliLongMarks marks;
    CliPagesNews news;
    PlatformPoolPass pass;
    int due;
} CliLongWalk;

// the files that the worker walked, which it alone reads and writes
static CliLongKept s_long_kept[CLI_LONG_KEPT];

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
    if (!taken->due)
    {
        EMBED_ATOMIC_STORE(&s_long_going, 0u);
        return;
    }
    CliTreeBranch branch;
    EMBED_CALL(cli_symbols_tree_at.branch_read, CliSymbolsTreeAtCfg, .file = file, .branch_out = &branch);
    EMBED_CALL(cli_symbols_tree_branch_path.branch_path_read, CliSymbolsTreeBranchPathCfg, .branch = &branch,
               .path_out = taken->path);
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

// the cell of a branch copied for the worker, and how many declarations are in it
typedef struct
{
    const CliLongWalk *walk;
    CliTreeBranch branch;
    char *copy;
} CliLongCopy;

static void cli_long_copy_job(void *context)
{
    // Explicit cast reads the context as the copy that the job makes
    CliLongCopy *const copied = (CliLongCopy *)context;
    if (cli_long_branch(copied->walk, &copied->branch) == BRANCHES_MAX)
    {
        return;
    }
    copied->copy = g_platform_guard->temporary_buf_alloc(copied->branch.bytes, g_code_owner);
    if (copied->copy != EMBED_NULL)
    {
        (void)g_platform_guard->movable_buf_read(&(CarcerMovableCfg){
            .cell = copied->branch.cell, .offset = 0u, .dst = copied->copy, .bytes = copied->branch.bytes});
    }
}

// the marks of `kept` given back, with its place
static void cli_long_kept_released(CliLongKept *kept)
{
    (void)g_platform_guard->movable_buf_release(kept->cell, g_code_owner);
    *kept = (CliLongKept){0};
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
static void cli_long_kept_put(const CliLongWalk *walk)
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
    cli_long_kept_released(kept);
    const embed_word marks = (embed_word)walk->marks.count * EMBED_SIZEOF(CliLongMark);
    kept->cell = g_platform_guard->movable_buf_alloc(marks + walk->marks.used, g_code_owner);
    if (kept->cell == EMBED_NULL)
    {
        return;
    }
    (void)g_platform_guard->movable_buf_write(
        &(CarcerMovableCfg){.cell = kept->cell, .src = walk->marks.mark, .bytes = marks});
    (void)g_platform_guard->movable_buf_write(
        &(CarcerMovableCfg){.cell = kept->cell, .offset = marks, .src = walk->marks.states, .bytes = walk->marks.used});
    memor.cpy(&(MemoriaCfg){.dst = kept->path, .src = walk->path, .bytes = EMBED_SIZEOF(kept->path)});
    memor.cpy(&(MemoriaCfg){.dst = kept->full, .src = walk->full, .bytes = EMBED_SIZEOF(kept->full)});
    kept->used = 1;
    kept->generation = walk->generation;
    kept->stamp = walk->stamp;
    kept->serial = walk->serial;
    kept->marks = walk->marks.count;
    kept->states = walk->marks.used;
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
}

// The branch of `kept` read into the cells of `walk`, with its marks. Each declaration goes in as the walk of its line
// put it, and thus a name that an edit took leaves no bytes. 1, or 0 where the cells cannot meet them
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
    if (copied.copy == EMBED_NULL)
    {
        return 0;
    }
    const CliDeclaration *const declared =
        EMBED_CALL(cli_symbols_tree_branch_scratch.branch_copy_declarations, CliSymbolsTreeBranchScratchCfg,
                   .branch = &copied.branch, .scratch_read = copied.copy);
    for (unsigned int at = 0u; at < copied.branch.count; at += 1u)
    {
        EMBED_CALL(cli_leaf_declare, DeclaredCfg, .context = walk->cells, .name = copied.copy + declared[at].name,
                   .length = declared[at].length, .type = copied.copy + declared[at].type, .line = declared[at].line);
    }
    const int whole = walk->cells->read_count == copied.branch.count;
    g_platform_guard->buf_release(copied.copy, g_code_owner);
    return whole;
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

// The `size` bytes of whole lines at the start of the walk's text colored as the part of the mark `at`, or as the
// start of it. The text ends with them where `ended` is 1. 1, or 0 where the grammar or the cells refused them
static int cli_long_colored(CliLongWalk *walk, unsigned int at, unsigned long long size, int ended)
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
    // the code reads the file's bytes as its text
    EMBED_CALL(cli_symbols_path_read_languages_internal.declared_in, CliSymbolsPathReadLanguagesCtx, .path = walk->path,
               .text = (const char *)cells->file_bytes, .size = size, .each = cli_leaf_declare, .context = cells,
               .state = state, .line = &line, .more = !ended, .colored = &colored);
    const unsigned int to = ended ? 0xffffffffu : line;
    return colored && cli_long_declared_joined(cells, before, from, to) &&
           cli_long_marks_walked(&walk->marks, at, to, ended, state);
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
           cli_long_marks_walked(&walk->marks, at, to, ended, state);
}

// one read of the file at the byte of the last mark: 1, or 0 where the file does not read
static int cli_long_file_read(const CliLongWalk *walk, unsigned long long from, unsigned long long *got)
{
    return EMBED_CALL(path_from_internal.file_read_at, PathFromCtx, .path = walk->full, .from = from,
                      .bytes_bytes = walk->cells->file_bytes, .count_u64 = CLI_SYMBOLS_LARGEST, .got = got);
}

// The start of the part of the last mark walked from the file. A line longer than a read has no declaration that a
// reader could show. The walk passes over it, and the next line starts in the state that it started in
static int cli_long_file_walked(CliLongWalk *walk, unsigned int at)
{
    unsigned long long got = 0ULL;
    if (!cli_long_file_read(walk, walk->from, &got))
    {
        return 0;
    }
    const int ends = got < CLI_SYMBOLS_LARGEST;
    // the code reads the file's bytes as its text
    const unsigned long long cut = cli_long_cut((const char *)walk->cells->file_bytes, got, ends);
    if (cut != 0ULL)
    {
        walk->from += cut;
        return cli_long_colored(walk, at, cut, ends && (cut == got));
    }
    const unsigned char *newline = EMBED_NULL;
    while (newline == EMBED_NULL)
    {
        walk->from += got;
        if ((got < CLI_SYMBOLS_LARGEST) || !cli_long_file_read(walk, walk->from, &got))
        {
            return (got < CLI_SYMBOLS_LARGEST) && cli_long_passed(walk, at, 0u, 1);
        }
        newline = memor.chr(&(MemoriaCfg){.src = walk->cells->file_bytes, .val = '\n', .bytes = got});
    }
    walk->from += (unsigned long long)(newline - walk->cells->file_bytes) + 1ULL;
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
    return cli_long_colored(walk, at, cut, read.ended && (cut == read.size));
}

// Each part of `walk` that is due walked. 1 where none is due any more, 0 where the walk is not due or a read failed,
// and -1 where the pool refused a pass
static int cli_long_parts_walked(CliLongWalk *walk)
{
    unsigned int asked = 0u;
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
        asked += 1u;
        if ((asked % CLI_LONG_ASKS) == 0u)
        {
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
            const int follows = (kept->serial == walk->news.serial) || (kept->stamp == walk->news.base);
            if (follows && (walk->news.edits.count == 0u))
            {
                cli_long_stamped(walk, kept, walk->news.serial);
                continue;
            }
            cli_long_begun(walk, kept);
            const int made = cli_long_loaded(walk, kept);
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

// how many times the worker gave an open text its time to tell, which the worker alone counts
static unsigned int s_long_tells;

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
    CliLongKept *const kept = cli_long_kept_at(walk->path, EMBED_NULL);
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
    walk->cells = EMBED_NULL;
    walk->marks = (CliLongMarks){0};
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

int cli_long_going(void)
{
    return EMBED_ATOMIC_LOAD(&s_long_going) != 0u;
}

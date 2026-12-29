// tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
// SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
// symbols_long.c: the walk of the long files of the tree, on a worker of its own.
//
// The mark is in the branch, and thus the tree is the queue. It has a place for each file that it can name, and no
// caller waits for room. The worker takes the next marked branch until none has a mark.
//
// It reads a window of the file at a time, up to the last line end in it. The state of the grammar and the number of
// the line go from one window to the next. Between two windows it lets its pass of the pool go. It also asks the tree
// whether the walk is still due. A save in the middle of a walk thus ends it, and the next walk reads the new file
#include "symbols_long.h"
#include "base/job_ring/job_workers.h"
#include "platform/platform.h"
#include "symbols_branch.h"

// 1 from the mark that pushes the worker's job to the end of that job. Only a job of the tree writes it
static embed_atomic_u32 s_long_going;

// one mark as a job of the tree, and whether its caller pushes the job of the worker
typedef struct
{
    const char *path;
    unsigned long long written;
    unsigned long long generation;
    int push;
} CliLongMark;

// the walk of one long file: its path, its stamp, the generation of the tree, and whether the walk is still due
typedef struct
{
    char path[PATH_MAX_LEN];
    unsigned long long written;
    unsigned long long generation;
    const CliTreeWalk *walk;
    int due;
} CliLongWalk;

static void cli_long_mark_job(void *context)
{
    // Explicit cast reads the context as the mark that the job puts
    CliLongMark *const mark = (CliLongMark *)context;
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
    if (branch.awaited != mark->written)
    {
        branch.awaited = mark->written;
        branch.awaits = 1;
        mark->push = (EMBED_ATOMIC_LOAD(&s_long_going) == 0u);
        EMBED_ATOMIC_STORE(&s_long_going, 1u);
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

// The place of the branch of `walk`, read into `branch`, or BRANCHES_MAX where the walk is not due any more. The
// caller runs in a job of the tree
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
    return (branch->awaited == walk->written) ? file : BRANCHES_MAX;
}

static void cli_long_due_job(void *context)
{
    // Explicit cast reads the context as the walk that the job asks for
    CliLongWalk *const walk = (CliLongWalk *)context;
    CliTreeBranch branch;
    walk->due = (cli_long_branch(walk, &branch) != BRANCHES_MAX);
}

// The end of a walk. Its declarations go to the branch where it is still due and read the file whole. The mark of a
// walk that did not goes, and the next walk of the tree then marks the branch again
static void cli_long_ended_job(void *context)
{
    // Explicit cast reads the context as the walk that ended
    const CliLongWalk *const walk = (const CliLongWalk *)context;
    CliTreeBranch branch;
    const unsigned int file = cli_long_branch(walk, &branch);
    if ((file == BRANCHES_MAX) ||
        ((walk->walk != EMBED_NULL) && (cli_tree_walk_joined(walk->path, walk->written, walk->walk) != 0)))
    {
        return;
    }
    branch.awaited = 0ULL;
    EMBED_CALL(cli_symbols_tree_at.branch_write, CliSymbolsTreeAtCfg, .file = file, .branch = &branch);
}

// The bytes of the window that end a line, `got` of them read. The whole window where the file ends in it, and 0 where
// no line ends in it
static unsigned long long cli_long_cut(const unsigned char *bytes, unsigned long long got, int ends)
{
    unsigned long long cut = got;
    while (!ends && (cut != 0ULL) && (bytes[cut - 1ULL] != '\n'))
    {
        cut -= 1ULL;
    }
    return cut;
}

// The windows of the file at `full` walked into `cells`. 1 where the walk read each of them, 0 where it is not due any
// more or a read failed, and -1 where the pool refused a pass.
//
// A line longer than a window has no declaration that a reader could show. The walk passes over it, and the line after
// it starts in the state that it started in
static int cli_long_windows(CliLongWalk *walk, CliTreeWalk *cells, const char *full, PlatformPoolPass *pass)
{
    char state[CLI_SYMBOLS_STATE] = "root";
    unsigned int line = 0u;
    unsigned long long from = 0ULL;
    int over = 0;
    for (;;)
    {
        unsigned long long got = 0ULL;
        if (!EMBED_CALL(path_from_internal.file_read_at, PathFromCtx, .path = full, .from = from,
                        .bytes_bytes = cells->file_bytes, .count_u64 = CLI_SYMBOLS_LARGEST, .got = &got))
        {
            return 0;
        }
        const int ends = (got < CLI_SYMBOLS_LARGEST);
        unsigned long long start = 0ULL;
        while (over && (start < got))
        {
            over = (cells->file_bytes[start] != '\n');
            start += 1ULL;
            line += over ? 0u : 1u;
        }
        const unsigned char *const bytes = cells->file_bytes + start;
        const unsigned long long cut = over ? 0ULL : cli_long_cut(bytes, got - start, ends);
        int colored = 1;
        if (cut != 0ULL)
        {
            // the code reads the file's bytes as its text
            EMBED_CALL(cli_symbols_path_read_languages_internal.declared_in, CliSymbolsPathReadLanguagesCtx,
                       .path = walk->path, .text = (const char *)bytes, .size = cut, .each = cli_leaf_declare,
                       .context = cells, .state = state, .line = &line, .more = !ends, .colored = &colored);
        }
        if (!colored || ends)
        {
            return colored;
        }
        // a window that starts at a line and ends none has the start of a line past its size
        over = over || ((cut == 0ULL) && (start == 0ULL));
        from += over ? got : (start + cut);
        platform_pool_pass_left(pass);
        if (!platform_pool_pass_entered(pass))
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

// one long file walked, and its declarations put in the tree. 0 where the pool refused a pass
static int cli_long_walked(CliLongWalk *walk, PlatformPoolPass *pass)
{
    char full[PATH_MAX_LEN];
    cli_tree_full(walk->path, full);
    CliTreeWalk *const cells = g_platform_guard->temporary_buf_alloc(EMBED_SIZEOF(*cells), g_code_owner);
    int read = 0;
    walk->walk = EMBED_NULL;
    if (cells != EMBED_NULL)
    {
        *cells = (CliTreeWalk){.grows = 1};
        cells->file_bytes = g_platform_guard->temporary_buf_alloc(CLI_SYMBOLS_LARGEST + FILE_SLACK, g_code_owner);
        read = (cells->file_bytes != EMBED_NULL) ? cli_long_windows(walk, cells, full, pass) : 0;
        if (read < 0)
        {
            return 0;
        }
        walk->walk = read ? cells : EMBED_NULL;
    }
    cli_tree_run(cli_long_ended_job, walk);
    if (cells != EMBED_NULL)
    {
        EMBED_CALL(cli_symbols_walk_released, SymbolsCtx, .walk = cells);
    }
    return 1;
}

// The job of the worker: each marked branch walked, until none has a mark. The worker stays for the next push. Where
// the pool refuses a pass, the process ends
static int cli_long_ran(void *job)
{
    // Explicit cast reads the job as the walk that the worker fills
    CliLongWalk *const walk = (CliLongWalk *)job;
    PlatformPoolPass pass;
    if (!platform_pool_pass_entered(&pass))
    {
        EMBED_ATOMIC_STORE(&s_long_going, 0u);
        return 0;
    }
    for (;;)
    {
        cli_tree_run(cli_long_take_job, walk);
        if (!walk->due)
        {
            platform_pool_pass_left(&pass);
            return 1;
        }
        if (!cli_long_walked(walk, &pass))
        {
            EMBED_ATOMIC_STORE(&s_long_going, 0u);
            return 0;
        }
    }
}

// One job at a time goes to the worker. The other place of the ring is for a job that a mark pushes as the last one
// ends
#define CLI_LONG_SHIFT 1u
static EmbedTicketRingSlot s_long_jobs[1u << CLI_LONG_SHIFT];
static JobWorkers s_long_worker = JOB_WORKERS_INIT(cli_long_ran, s_long_jobs, CLI_LONG_SHIFT);
static CliLongWalk s_long_walk;

void cli_long_marked(const char *path, unsigned long long written, unsigned long long generation)
{
    CliLongMark mark = {path, written, generation, 0};
    if (job_workers_started(&s_long_worker, 1u) == 0u)
    {
        return;
    }
    cli_tree_run(cli_long_mark_job, &mark);
    if (mark.push)
    {
        (void)job_workers_push(&s_long_worker, &s_long_walk);
    }
}

int cli_long_going(void)
{
    return EMBED_ATOMIC_LOAD(&s_long_going) != 0u;
}

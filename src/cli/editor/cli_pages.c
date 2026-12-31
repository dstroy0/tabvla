// tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
// SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
// cli_pages.c: a file opened paged. The code reads its index behind the page, and its lines from the disk and from the
// lines written over it. That is for the page and for the walk of its colors
#include "base/callback_cfg/callback_cfg.h"
#include "base/job_ring/job_ring.h"
#include "base/pool/pool.h"
#include "base/system_calls/command_line_base_calls.h"
#include "text/file_paging/file_paging.h"
#include "text/file_paging/file_saving.h"
#include "text/json_tree/json_tree.h"
#include "text/messages/messages.h"
#include "text/text.h"
#include "../code/symbols_long.h"
#include "document_internal.h"
#include "files.h"
#include "pages.h"
#include "pages_follow.h"
#include "pages_hits.h"
#include "pages_starts.h"

#include "embed_dispatch_layout.h"
#include "text/document/document_lines.h"

typedef struct CliPagesLinesCtx CliPagesLinesCtx;
typedef struct CliPagesLinesErrMsgCtx CliPagesLinesErrMsgCtx;
typedef struct CliPagesErrMsgCtx CliPagesErrMsgCtx;
typedef struct CliPagesOneCtx CliPagesOneCtx;
typedef struct CliPagesAnswerCtx CliPagesAnswerCtx;

// the max bytes of text that find searches at a time, with its units and its search each in cells of several times that
#define CLI_PAGE_FIND_TEXT (1u << 22u)

// the end of the shadow's name, after a dot and the file's name, beside the file
#define CLI_PAGE_SHADOW ".~"

// the end of the name that the file before a save takes beside, where edits came while the save went on
#define CLI_PAGE_BEFORE ".~before"

// the end of the name of the new file that a save writes beside
#define CLI_PAGE_NEXT ".saving"

// The numbers of a view's place (cli_pages_on_view). That is the lines about a moving view's rows that the code gives
// it. Also one more for each SPREAD lines of the step that it moved. That reaches as far as its next step can differ
// from the last, no more than the lines that a step reads.
//
// Also the lines about the rows of a view at rest and the minimap's that it saves. Also the bytes of whole lines that a
// step toward those reads, 16 lines at the least, and the max lines that it saves. Also the milliseconds within which a
// report follows the last, so that the view moves at the step between them
#define CLI_PAGE_EDGE 8ULL
#define CLI_PAGE_SPREAD 4ULL
#define CLI_PAGE_ADJACENT 100ULL
#define CLI_PAGE_REMAINDER_BYTES (128ULL * 1024ULL)
#define CLI_PAGE_REMAINDER_MIN 16ULL
#define CLI_PAGE_SAVED 2000ULL
#define CLI_PAGE_STILL 100ULL

// the max paged texts open at once
#define CLI_PAGED_MAX 64u

// A paged text in a fixed place of its own, taken when it opens. The code gives it back once the caller lets it go and
// its index stopped. That is the next stored, its key, and its file open paged with the shadow beside it. Also the
// thread that reads its index behind the view.
//
// Also the view that the page reported last: whether it reported one, the line at its top and the millisecond of the
// report. Last, what it tells the tree about its edits, which stays after its close until a text takes the place
typedef struct CliPaged
{
    int reserved;
    struct CliPaged *next;
    char key[NAME_MAX_LEN];
    FilePaged paged;
    Thread reader;
    // the lines that the text had before its file grew, until the tree has the new ones. 0 where it did not grow
    unsigned long long grown_from;
    int viewed;
    unsigned long long view_top;
    unsigned long long view_at;
    // the file that the text saves to, with its last save (file_saving.h)
    FileSaving saving;
    CliPagesFollowed followed;
} CliPaged;

// `run` with `context` run as one job of the pages (cli_pages.c)
static void cli_pages_run(void (*run)(void *context), void *context);
// the paged text stored under `key`, or EMBED_NULL with why given. The callers of this and of the calls below run in a
// job of the pages (cli_pages.c)
static CliPaged *cli_paged_get(const CliPagesErrMsgCtx *args);
// the answer of a call of file_paging over `one`: 1 where it is FILE_PAGE_DONE, else 0 with why given. A line longer
// than a read names `line`, and a write that failed names `path` (cli_pages.c)
static int cli_page_answered(const CliPagesAnswerCtx *args);
// the text's lines from `from` to before `to`, as far as it holds them, into `lines`. 1, or 0 with why given
// (cli_pages.c)
static int cli_page_lines_get(const CliPagesLinesErrMsgCtx *args);
// the lines of `one` from `from`, up to `*block_max` of them and none past `total`, read whole into `lines`
// (file_paging_block_read). 1, or 0 with why given (cli_pages.c)
static int cli_page_block_read(const CliPagesLinesCtx *args);
// the text's shape, written (cli_pages.c)
static void cli_page_shape_write(const CliPagesOneCtx *args);
// the file at `path`, opened as the text `key`. Its index reads behind where `behind` asks for it, and is whole before
// the call answers where not. 1, or 0 with why given (cli_pages.c)
static int cli_page_open_read_state(const CliPagesErrMsgCtx *args);

struct CliPagesLinesCtx
{
    FilePageLines *lines;
    VerbaLinea *err_msg;
    CliPaged *one;
    unsigned long long from;
    unsigned long long total;
    unsigned long long *block_max;
    unsigned long long *to;
};

struct CliPagesLinesErrMsgCtx
{
    FilePageLines *lines;
    VerbaLinea *err_msg;
    CliPaged *one;
    unsigned long long from;
    unsigned long long to_value;
};

struct CliPagesErrMsgCtx
{
    VerbaLinea *err_msg;
    const char *key;
    VerbaLinea *out;
    const char *path;
    int behind;
    int shared;
};

struct CliPagesOneCtx
{
    CliPaged *one;
    VerbaLinea *out;
};

struct CliPagesAnswerCtx
{
    FilePageAnswer answer;
    const CliPaged *one;
    unsigned long long line;
    const char *path;
    VerbaLinea *err_msg;
};

typedef struct
{
    int (*page_block_read)(const CliPagesLinesCtx *args);
} CliPagesLinesNsTable;
EMBED_TABLE_LAYOUT(CliPagesLinesNsTable, page_block_read);
EMBED_TABLE_STORAGE CliPagesLinesNsTable cli_pages_lines_internal EMBED_UNUSED = {
    .page_block_read = cli_page_block_read,
};

typedef struct
{
    CliPaged *(*paged_get)(const CliPagesErrMsgCtx *args);
    int (*page_open_read_state)(const CliPagesErrMsgCtx *args);
} CliPagesErrMsgNs;
EMBED_TABLE_LAYOUT(CliPagesErrMsgNs, paged_get, page_open_read_state);
EMBED_TABLE_STORAGE CliPagesErrMsgNs cli_pages_err_msg_internal EMBED_UNUSED = {
    .paged_get = cli_paged_get,
    .page_open_read_state = cli_page_open_read_state,
};

typedef struct
{
    void (*page_shape_write)(const CliPagesOneCtx *args);
} CliPagesOneNs;
EMBED_TABLE_LAYOUT(CliPagesOneNs, page_shape_write);
EMBED_TABLE_STORAGE CliPagesOneNs cli_pages_one_internal EMBED_UNUSED = {
    .page_shape_write = cli_page_shape_write,
};

typedef struct
{
    int (*page_lines_get)(const CliPagesLinesErrMsgCtx *args);
} CliPagesLinesErrMsgNs;
EMBED_TABLE_LAYOUT(CliPagesLinesErrMsgNs, page_lines_get);
EMBED_TABLE_STORAGE CliPagesLinesErrMsgNs cli_pages_lines_err_msg_internal EMBED_UNUSED = {
    .page_lines_get = cli_page_lines_get,
};

typedef struct
{
    int (*page_answered)(const CliPagesAnswerCtx *args);
} CliPagesAnswerNs;
EMBED_TABLE_LAYOUT(CliPagesAnswerNs, page_answered);
EMBED_TABLE_STORAGE CliPagesAnswerNs cli_pages_answer_internal EMBED_UNUSED = {
    .page_answered = cli_page_answered,
};

// the first of the paged texts stored, which only a job of the pages reads and writes (cli_pages.c)
static CliPaged *s_cli_paged = EMBED_NULL;

// The places of the paged texts. A record has the index that its reader thread writes. Thus the records stay fixed
// outside the pool, where they punch no hole in the persistent tier
static CliPaged s_places[CLI_PAGED_MAX];

// the serial of the last text opened, which only a job of the pages counts
static unsigned long long s_serial;

// the wake of the indexes (cli_pages.c)
static Wake s_cli_index_wake = WAKE_INIT;

// The jobs of the pages, on a claim and job ring of their own
static JobRing s_pages_jobs = JOB_RING_INIT(s_pages_jobs);

static void cli_pages_run(void (*run)(void *context), void *context)
{
    job_ring_run(&s_pages_jobs, run, context);
}

typedef struct
{
    CliPaged *one;
    unsigned long long from;
    unsigned long long to;
    FilePageLines *lines;
    const CliPaged *one_read;
    unsigned long long size;
    const char *text;
    unsigned long long cut;
    unsigned long long *units;
    unsigned long long one_u64;
    unsigned long long other;
    unsigned long long total;
    const FilePageLines *lines_read;
    unsigned long long at;
    unsigned long long width;
    unsigned long long pivot;
    unsigned long long *from_pointer;
    unsigned long long *to_pointer;
    int below;
    int moving;
    const CliPagesView *view;
    unsigned long long last;
    int follows;
} PagesCtx;

// a paged text let go: the code takes it off the texts stored. It stops its index before it gives the cells back, since
// its reader writes into them. Then it closes the file, which removes its shadow, and gives its place back
EMBED_INLINE void pages_let_go(const PagesCtx *args)
{
    CliPaged **link = &s_cli_paged;
    while ((*link != EMBED_NULL) && (*link != args->one))
    {
        link = &(*link)->next;
    }
    if (*link != EMBED_NULL)
    {
        *link = args->one->next;
    }
    FilePageIndex *const index = &args->one->paged.index;
    // the next open of the file takes the index of this text, and reads none of its lines again
    FilePageStarts starts = {0};
    if (file_paging_starts_of(&args->one->paged, &starts))
    {
        cli_pages_starts_put(args->one->saving.file, args->one->followed.file_stamp, &starts);
        file_paging_starts_free(&starts);
    }
    EMBED_ATOMIC_STORE(&index->cancel, 1u);
    unsigned int wake_seen = EMBED_CALL(wake_internal.wake_read, WakeCtx, .wake = &s_cli_index_wake);
    while (EMBED_ATOMIC_LOAD(&index->read_state))
    {
        EMBED_CALL(wake_internal.wake_wait_seen, WakeCtx, .wake = &s_cli_index_wake, .seen = wake_seen);
        wake_seen = EMBED_CALL(wake_internal.wake_read, WakeCtx, .wake = &s_cli_index_wake);
    }
    EMBED_CALL(file_saving_close, FileSavingCfg, .saving = &args->one->saving);
    args->one->followed.closed = 1;
    args->one->followed.told = args->one->followed.followed;
    args->one->reserved = 0;
}

static CliPaged *cli_paged_get(const CliPagesErrMsgCtx *args)
{
    for (CliPaged *one = s_cli_paged; one != EMBED_NULL; one = one->next)
    {
        if (cellul.eq(&(CatenaFinitaCfg){.src = one->key, .other = args->key, .cap = POOL_BYTES}))
        {
            return one;
        }
    }
    command_line_message_put(&(MessageCfg){.id = "pages.no-paged-text-stored",
                                           .out = args->err_msg,
                                           .names = (const char *const[]){"key"},
                                           .values = (const char *const[]){args->key},
                                           .count = 1u});
    return EMBED_NULL;
}

static int cli_page_answered(const CliPagesAnswerCtx *args)
{
    const CliPaged *const one = args->one;
    switch (args->answer)
    {
    case FILE_PAGE_DONE:
        return 1;
    case FILE_PAGE_UNINDEXED:
        mmgr_line_put(args->err_msg, command_line_message("pages.index-did-not-read"));
        break;
    case FILE_PAGE_NO_ROOM:
        mmgr_line_put(args->err_msg, command_line_message("pages-lines.not-enough-memory-lines"));
        break;
    case FILE_PAGE_SHADOW_UNREAD:
    case FILE_PAGE_SHADOW_UNWRITTEN:
        command_line_message_put(&(MessageCfg){
            .id = (args->answer == FILE_PAGE_SHADOW_UNREAD) ? "pages.cannot-read-3" : "pages-edit.cannot-write",
            .out = args->err_msg,
            .names = (const char *const[]){"shadow"},
            .values = (const char *const[]){one->paged.shadow},
            .count = 1u});
        break;
    case FILE_PAGE_LINE_LONGER:
    case FILE_PAGE_PAST_TEXT:
        command_line_message_put(&(MessageCfg){
            .id = (args->answer == FILE_PAGE_LINE_LONGER) ? "pages-lines.line-longer-than-reading"
                                                          : "pages-edit.edit-reaches-past-text",
            .out = args->err_msg,
            .number_names = (const char *const[]){(args->answer == FILE_PAGE_LINE_LONGER) ? "ull" : "line"},
            .numbers = &args->line,
            .number_count = 1u});
        break;
    case FILE_PAGE_PUT_LARGER:
        command_line_message_put(&(MessageCfg){.id = "pages-edit.lines-written-over-more",
                                               .out = args->err_msg,
                                               .names = (const char *const[]){"key"},
                                               .values = (const char *const[]){one->key},
                                               .count = 1u});
        break;
    case FILE_PAGE_INDEX_OPEN:
        mmgr_line_put(args->err_msg, command_line_message("pages-edit.file-still-being-read"));
        break;
    case FILE_PAGE_UNWRITTEN:
        command_line_message_put(&(MessageCfg){.id = "archive-write.cannot-write",
                                               .out = args->err_msg,
                                               .names = (const char *const[]){"adjacent"},
                                               .values = (const char *const[]){args->path},
                                               .count = 1u});
        break;
    case FILE_PAGE_CHANGED:
        command_line_message_put(&(MessageCfg){.id = "pages-edit.file-changed",
                                               .out = args->err_msg,
                                               .names = (const char *const[]){"path"},
                                               .values = (const char *const[]){args->path},
                                               .count = 1u});
        break;
    case FILE_PAGE_UNREAD:
    default:
        mmgr_line_put(args->err_msg, command_line_message("pages.cannot-read-2"));
        break;
    }
    return 0;
}

// The index of a paged text's file, read a chunk at a time (file_paging_index_read). A reader behind the view is a
// thread that no caller waits for. The waiters on the index wake as the read ends, whole or refused a pass of the pool.
// The index lies in a fixed place of the paged texts, outside the pool. Thus a close of the text that waits on the read
// ends, and the drain of the pool's close ends with it
static void cli_index_read(void *context)
{
    // Explicit cast reads the context as the file whose index the reader writes
    EMBED_CALL(file_paging_index_read, FilePagingCfg, .paged = (FilePaged *)context);
    EMBED_CALL(wake_internal.wake_all, WakeCtx, .wake = &s_cli_index_wake);
    // a frame drawn before this end has the lines of a part of the index, and the window draws it again
    cli_document_colored_wake();
}

static void cli_page_shape_write(const CliPagesOneCtx *args)
{
    if (args->out == EMBED_NULL)
    {
        return;
    }
    int done = 0;
    const unsigned long long lines =
        EMBED_CALL(file_paging_total, FilePagingCfg, .paged = &args->one->paged, .done = &done);
    mmgr_line_put(args->out, "{\"lines\":");
    mmgr_line_decimal(args->out, lines, 0u);
    mmgr_line_put(args->out, done ? ",\"indexed\":true,\"size\":" : ",\"indexed\":false,\"size\":");
    mmgr_line_decimal(args->out, args->one->paged.size, 0u);
    mmgr_line_ch(args->out, '}');
}

static int cli_page_open_read_state(const CliPagesErrMsgCtx *args)
{
    unsigned long long size = 0ULL;
    if (!EMBED_CALL(path_size_internal.file_size, PathSizeCtx, .path = args->path, .size_pointer = &size))
    {
        command_line_message_put(&(MessageCfg){.id = "pages.cannot-read",
                                               .out = args->err_msg,
                                               .names = (const char *const[]){"path"},
                                               .values = (const char *const[]){args->path},
                                               .count = 1u});
        return 0;
    }
    // the code lets go a text stored under the key already first, and stops its index and removes its shadow
    CliPaged *one = s_cli_paged;
    while ((one != EMBED_NULL) &&
           (!cellul.eq(&(CatenaFinitaCfg){.src = one->key, .other = args->key, .cap = POOL_BYTES})))
    {
        one = one->next;
    }
    if (one != EMBED_NULL)
    {
        EMBED_CALL(pages_let_go, PagesCtx, .one = one);
    }
    // a place whose last text still tells the tree of its close comes after the others
    one = EMBED_NULL;
    for (unsigned int at = 0u; (one == EMBED_NULL) && (at < (2u * CLI_PAGED_MAX)); at += 1u)
    {
        CliPaged *const place = &s_places[at % CLI_PAGED_MAX];
        one = ((place->reserved == 0) && ((at >= CLI_PAGED_MAX) || !place->followed.told)) ? place : EMBED_NULL;
    }
    if (one == EMBED_NULL)
    {
        mmgr_line_put(args->err_msg, command_line_message("pages.not-enough-memory-paged"));
        return 0;
    }
    memor.set(&(MemoriaCfg){.dst = one, .val = 0, .bytes = EMBED_SIZEOF(*one)});
    char shadow[PLATFORM_PATH_BYTES];
    // the stamp and the mark of the file come before the open, and a change between the two does not go past them
    s_serial += 1ULL;
    one->followed.serial = s_serial;
    one->followed.file_stamp = cli_long_stamp(args->path);
    one->followed.base = one->followed.file_stamp;
    const int beside = EMBED_CALL(file_saving_opened, FileSavingOpenCfg, .saving = &one->saving, .paged = &one->paged,
                                  .path = args->path, .ending_before = CLI_PAGE_BEFORE, .ending_next = CLI_PAGE_NEXT,
                                  .shared = args->shared) &&
                       EMBED_CALL(file_saving_adjacent, FileSavingPathCfg, .path = args->path,
                                  .ending = CLI_PAGE_SHADOW, .adjacent = shadow, .capacity = EMBED_SIZEOF(shadow));
    FilePageStarts starts = {0};
    cli_pages_starts_get(one->saving.file, one->followed.file_stamp, &starts);
    const FilePageAnswer opened =
        beside ? EMBED_CALL(file_paging_open, FilePagingOpenCfg, .paged = &one->paged, .path = args->path,
                            .shadow = shadow, .starts = &starts, .owner = g_editor_owner)
               : FILE_PAGE_UNREAD;
    file_paging_starts_free(&starts);
    if (opened == FILE_PAGE_NO_ROOM)
    {
        mmgr_line_put(args->err_msg, command_line_message("pages.not-enough-memory-paged"));
        return 0;
    }
    if (opened != FILE_PAGE_DONE)
    {
        command_line_message_put(&(MessageCfg){.id = "pages.cannot-read",
                                               .out = args->err_msg,
                                               .names = (const char *const[]){"path"},
                                               .values = (const char *const[]){args->path},
                                               .count = 1u});
        return 0;
    }
    one->reserved = 1;
    // a view's key holds its file's path, and the record keeps it in a name's room, as the view keeps its own
    VerbaLinea keyed = {one->key, EMBED_SIZEOF(one->key), 0ULL};
    mmgr_line_put(&keyed, args->key);
    (void)mmgr_line_finish(&keyed);
    one->next = s_cli_paged;
    s_cli_paged = one;
    one->reader = (Thread){cli_index_read, &one->paged};
    // an index that came with the open has no line to read
    if (!EMBED_ATOMIC_LOAD(&one->paged.index.done) &&
        (!args->behind || !EMBED_CALL(thread_internal.thread_start, ThreadCtx, .thread = &one->reader)))
    {
        cli_index_read(&one->paged);
    }
    EMBED_CALL(cli_pages_one_internal.page_shape_write, CliPagesOneCtx, .one = one, .out = args->out);
    return 1;
}

static int cli_pages_open_run(const CliPagesPathCfg *args)
{
    const int opened =
        EMBED_CALL(cli_pages_err_msg_internal.page_open_read_state, CliPagesErrMsgCtx, .key = args->key,
                   .path = args->path, .behind = 1, .shared = args->shared, .out = args->out, .err_msg = args->err_msg);
    return opened;
}

// One call of cli_pages_open as a job of the pages: its arguments, and its result as the job ends
typedef struct
{
    const CliPagesPathCfg *args;
    int result;
} CliPagesJobPagesOpen;

// the job of cli_pages_open, run by the thread that holds the claim of the pages
static void cli_pages_open_job(void *context)
{
    // Explicit cast reads the context as the call that the job runs
    CliPagesJobPagesOpen *const call = (CliPagesJobPagesOpen *)context;
    call->result = cli_pages_open_run(call->args);
}

int cli_pages_open(const CliPagesPathCfg *args)
{
    CliPagesJobPagesOpen call = {args, 0};
    pages_taken_settled(args->key, 1);
    cli_pages_run(cli_pages_open_job, &call);
    // the open can close a text under the same key
    cli_long_told();
    return call.result;
}

static int cli_pages_shape_run(const CliPagesPathCfg *args)
{
    CliPaged *const one =
        EMBED_CALL(cli_pages_err_msg_internal.paged_get, CliPagesErrMsgCtx, .key = args->key, .err_msg = args->err_msg);
    if (one != EMBED_NULL)
    {
        EMBED_CALL(cli_pages_one_internal.page_shape_write, CliPagesOneCtx, .one = one, .out = args->out);
    }
    return one != EMBED_NULL;
}

// One call of cli_pages_shape as a job of the pages: its arguments, and its result as the job ends
typedef struct
{
    const CliPagesPathCfg *args;
    int result;
} CliPagesJobPagesShape;

// the job of cli_pages_shape, run by the thread that holds the claim of the pages
static void cli_pages_shape_job(void *context)
{
    // Explicit cast reads the context as the call that the job runs
    CliPagesJobPagesShape *const call = (CliPagesJobPagesShape *)context;
    call->result = cli_pages_shape_run(call->args);
}

int cli_pages_shape(const CliPagesPathCfg *args)
{
    CliPagesJobPagesShape call = {args, 0};
    cli_pages_run(cli_pages_shape_job, &call);
    return call.result;
}

static int cli_page_lines_get(const CliPagesLinesErrMsgCtx *args)
{
    const FilePageAnswer answer = EMBED_CALL(file_paging_lines_get, FilePagingReadCfg, .paged = &args->one->paged,
                                             .from = args->from, .to = args->to_value, .lines = args->lines);
    return EMBED_CALL(cli_pages_answer_internal.page_answered, CliPagesAnswerCtx, .answer = answer, .one = args->one,
                      .err_msg = args->err_msg);
}

static int cli_page_block_read(const CliPagesLinesCtx *args)
{
    unsigned long long line = 0ULL;
    const FilePageAnswer answer = EMBED_CALL(file_paging_block_read, FilePagingBlockCfg, .paged = &args->one->paged,
                                             .from = args->from, .total = args->total, .block_max = args->block_max,
                                             .to = args->to, .line = &line, .lines = args->lines);
    return EMBED_CALL(cli_pages_answer_internal.page_answered, CliPagesAnswerCtx, .answer = answer, .one = args->one,
                      .line = line, .err_msg = args->err_msg);
}

// the bytes of the first `cut` characters of the `size` bytes of UTF-8 at `text`. That is all of them where `cut` is 0
// or they hold no more. Also the length of all of them in UTF-16's units, into `units`
EMBED_INLINE unsigned long long pages_cut_bytes(const PagesCtx *args)
{
    unsigned long long *units = args->units;
    unsigned long long characters = 0ULL;
    unsigned long long bytes = args->size;
    unsigned long long counted = 0ULL;
    for (unsigned long long at = 0ULL; at < args->size; at += 1ULL)
    {
        const unsigned char byte = (unsigned char)args->text[at];
        // a byte that continues a character starts none, and a character of four bytes is two of UTF-16's units
        if ((byte & 0xc0u) != 0x80u)
        {
            bytes = ((args->cut != 0ULL) && (characters == args->cut) && (bytes == args->size)) ? at : bytes;
            characters += 1ULL;
            counted += (byte >= 0xf0u) ? 2ULL : 1ULL;
        }
    }
    *units = counted;
    return bytes;
}

static int cli_pages_count_run(const CliPagesCfg *args)
{
    unsigned long long *lines = args->lines;
    char why[NAME_MAX_LEN];
    VerbaLinea err_msg = {why, EMBED_SIZEOF(why), 0ULL};
    CliPaged *const one =
        EMBED_CALL(cli_pages_err_msg_internal.paged_get, CliPagesErrMsgCtx, .key = args->key, .err_msg = &err_msg);
    if (one != EMBED_NULL)
    {
        *lines = EMBED_CALL(file_paging_total, FilePagingCfg, .paged = &one->paged, .done = args->whole);
    }
    return one != EMBED_NULL;
}

// One call of cli_pages_count as a job of the pages: its arguments, and its result as the job ends
typedef struct
{
    const CliPagesCfg *args;
    int result;
} CliPagesJobPagesCount;

// the job of cli_pages_count, run by the thread that holds the claim of the pages
static void cli_pages_count_job(void *context)
{
    // Explicit cast reads the context as the call that the job runs
    CliPagesJobPagesCount *const call = (CliPagesJobPagesCount *)context;
    call->result = cli_pages_count_run(call->args);
}

int cli_pages_count(const CliPagesCfg *args)
{
    CliPagesJobPagesCount call = {args, 0};
    cli_pages_run(cli_pages_count_job, &call);
    return call.result;
}

// One look of cli_pages_whole as a job of the pages: the key, and the lines read so far. Then whether the text is
// there, and whether its index ended. An index ends whole, or ends where the close of the pool refused its read a pass
typedef struct
{
    const char *key;
    unsigned long long *lines;
    int found;
    int ended;
} CliPagesJobPagesWhole;

// the job of one look of cli_pages_whole, run by the thread that holds the claim of the pages
static void cli_pages_whole_job(void *context)
{
    // Explicit cast reads the context as the look that the job runs
    CliPagesJobPagesWhole *const look = (CliPagesJobPagesWhole *)context;
    char why[NAME_MAX_LEN];
    VerbaLinea err_msg = {why, EMBED_SIZEOF(why), 0ULL};
    CliPaged *const one =
        EMBED_CALL(cli_pages_err_msg_internal.paged_get, CliPagesErrMsgCtx, .key = look->key, .err_msg = &err_msg);
    look->found = (one != EMBED_NULL);
    if (one != EMBED_NULL)
    {
        int done = 0;
        *look->lines = EMBED_CALL(file_paging_total, FilePagingCfg, .paged = &one->paged, .done = &done);
        look->ended = done || (EMBED_ATOMIC_LOAD(&one->paged.index.read_state) == 0u);
    }
}

int cli_pages_whole(const CliPagesCfg *args)
{
    // the call reads the wake before the look. Thus an index that ends between the two ends the wait at once
    for (;;)
    {
        const unsigned int seen = EMBED_CALL(wake_internal.wake_read, WakeCtx, .wake = &s_cli_index_wake);
        CliPagesJobPagesWhole look = {args->key, args->lines, 0, 0};
        cli_pages_run(cli_pages_whole_job, &look);
        if (!look.found || look.ended)
        {
            return look.found;
        }
        EMBED_CALL(wake_internal.wake_wait_seen, WakeCtx, .wake = &s_cli_index_wake, .seen = seen);
    }
}

static char *cli_pages_lines_alloc_run(const CliPagesFromCfg *args)
{
    unsigned long long *count = args->count;
    *count = 0ULL;
    char why[PATH_MAX_LEN];
    VerbaLinea err_msg = {why, EMBED_SIZEOF(why), 0ULL};
    const unsigned long long required = (args->to > args->from) ? (args->to - args->from) : 1ULL;
    FilePageLines lines = {.owner = g_editor_owner};
    CliPaged *const one =
        EMBED_CALL(cli_pages_err_msg_internal.paged_get, CliPagesErrMsgCtx, .key = args->key, .err_msg = &err_msg);
    const int read = (one != EMBED_NULL) &&
                     EMBED_CALL(cli_pages_lines_err_msg_internal.page_lines_get, CliPagesLinesErrMsgCtx, .one = one,
                                .from = args->from, .to_value = args->to, .lines = &lines, .err_msg = &err_msg) &&
                     !lines.full;
    // Each line as UTF-8 and its NUL, in a cell of the caller's call, which gives it back as it ends. A byte that
    // starts no whole character goes as U+FFFD, three bytes. A caller that takes the lengths gets the bytes as they are
    const int raw = args->length != EMBED_NULL;
    const unsigned long long size = ((raw ? 1ULL : 3ULL) * lines.used) + lines.count + 1ULL;
    char *const text = read ? g_platform_guard->temporary_buf_alloc(size, args->owner) : EMBED_NULL;
    const unsigned long long reserved = (lines.count < required) ? lines.count : required;
    unsigned long long at = 0ULL;
    for (unsigned long long each = 0ULL; (text != EMBED_NULL) && (each < reserved); each += 1ULL)
    {
        args->line[each] = text + at;
        if (raw)
        {
            memor.cpy(&(MemoriaCfg){
                .dst = text + at, .src = lines.text + lines.start[each], .bytes = (embed_word)lines.length[each]});
            args->length[each] = lines.length[each];
            at += lines.length[each];
        }
        else
        {
            VerbaLinea lossy = {text + at, size - at, 0ULL};
            const char *const line = lines.text + lines.start[each];
            unsigned long long from = 0ULL;
            while (from < lines.length[each])
            {
                // a zero byte would end the line for its readers, and goes as U+FFFD too
                const char *const zero = (const char *)memor.chr(
                    &(MemoriaCfg){.src = line + from, .bytes = (embed_word)(lines.length[each] - from), .val = 0});
                // Explicit casts take the bytes before the zero, and read the chars of the line as bytes
                const unsigned long long end =
                    (zero != EMBED_NULL) ? (unsigned long long)(zero - line) : lines.length[each];
                EMBED_CALL(json_tree_length_out.lossy, JsonTreeLengthOutCfg, .out = &lossy,
                           .text_bytes = (const unsigned char *)line + from, .length = end - from);
                mmgr_line_put(&lossy, (zero != EMBED_NULL) ? "\xef\xbf\xbd" : "");
                from = end + 1ULL;
            }
            at += lossy.at;
        }
        text[at] = '\0';
        at += 1ULL;
    }
    *count = (text != EMBED_NULL) ? reserved : 0ULL;
    EMBED_CALL(file_paging_lines_free, FilePagingLinesCfg, .lines = &lines);
    return text;
}

// One call of cli_pages_lines_alloc as a job of the pages: its arguments, and its result as the job ends
typedef struct
{
    const CliPagesFromCfg *args;
    char *result;
} CliPagesJobPagesLinesAlloc;

// the job of cli_pages_lines_alloc, run by the thread that holds the claim of the pages
static void cli_pages_lines_alloc_job(void *context)
{
    // Explicit cast reads the context as the call that the job runs
    CliPagesJobPagesLinesAlloc *const call = (CliPagesJobPagesLinesAlloc *)context;
    call->result = cli_pages_lines_alloc_run(call->args);
}

char *cli_pages_lines_alloc(const CliPagesFromCfg *args)
{
    CliPagesJobPagesLinesAlloc call = {args, EMBED_NULL};
    cli_pages_run(cli_pages_lines_alloc_job, &call);
    return call.result;
}

// the lesser of two lines
EMBED_INLINE unsigned long long pages_min(const PagesCtx *args)
{
    return (args->one_u64 < args->other) ? args->one_u64 : args->other;
}

// the greater of two lines
EMBED_INLINE unsigned long long pages_max(const PagesCtx *args)
{
    return (args->one_u64 > args->other) ? args->one_u64 : args->other;
}

// the lines that a step of `one`, a text of `total` lines, reads: as many as REST_BYTES reach at the text's bytes a
// line. That is its size over its lines, with a line cut after `cut` characters that counts no more than those. The
// count is from REST_LEAST to half of SAVED
EMBED_INLINE unsigned long long pages_step(const PagesCtx *args)
{
    const unsigned long long whole = (args->total != 0ULL) ? ((args->one_read->paged.size / args->total) + 1ULL) : 1ULL;
    const unsigned long long each = ((args->cut != 0ULL) && ((args->cut + 1ULL) < whole)) ? (args->cut + 1ULL) : whole;
    const unsigned long long reached = (each != 0ULL) ? (CLI_PAGE_REMAINDER_BYTES / each) : CLI_PAGE_REMAINDER_BYTES;
    return EMBED_CALL(pages_min, PagesCtx,
                      .one_u64 = EMBED_CALL(pages_max, PagesCtx, .one_u64 = reached, .other = CLI_PAGE_REMAINDER_MIN),
                      .other = CLI_PAGE_SAVED / 2ULL);
}

// the rows the line `at` of `lines` takes in a view that wraps at `width` characters: as many as its UTF-16 units fill,
// one at the least
EMBED_INLINE unsigned long long pages_rows_get(const PagesCtx *args)
{
    unsigned long long units = 0ULL;
    (void)EMBED_CALL(pages_cut_bytes, PagesCtx, .text = args->lines_read->text + args->lines_read->start[args->at],
                     .size = args->lines_read->length[args->at], .cut = 0ULL, .units = &units);
    return ((args->width != 0ULL) && (units > args->width)) ? ((units + args->width - 1ULL) / args->width) : 1ULL;
}

// the lines of `one` from `from` to before `to`, read into `lines`, which the code reserves for them first. Returns 1
// where it read every one whole, else 0. The caller gives `lines` back either way
EMBED_INLINE int pages_positioned_read(const PagesCtx *args)
{
    CliPaged *one = args->one;
    unsigned long long from = args->from;
    unsigned long long to = args->to;
    FilePageLines *lines = args->lines;
    char why[NAME_MAX_LEN];
    VerbaLinea err_msg = {why, EMBED_SIZEOF(why), 0ULL};
    const unsigned long long required = to - from;
    *lines = (FilePageLines){.owner = g_editor_owner};
    return EMBED_CALL(cli_pages_lines_err_msg_internal.page_lines_get, CliPagesLinesErrMsgCtx, .one = one, .from = from,
                      .to_value = to, .lines = lines, .err_msg = &err_msg) &&
           !lines->full && (lines->count == required);
}

// the lines of `one` from `*from` to before `*to`, placed about the line `pivot` for a view that wraps at `width`
// characters. The code trims them to those that its rows take. That is as many on either side of `pivot` as fill the
// rows placed on that side, a line as many rows as its characters fill. They stay as placed where the view does not
// wrap, or the code cannot read the lines whole
EMBED_INLINE void pages_rows_trim(const PagesCtx *args)
{
    unsigned long long *from = args->from_pointer;
    unsigned long long *to = args->to_pointer;
    const int about = (args->width != 0ULL) && (args->pivot >= *from) && (args->pivot < *to);
    FilePageLines lines;
    if (about &&
        EMBED_CALL(pages_positioned_read, PagesCtx, .one = args->one, .from = *from, .to = *to, .lines = &lines))
    {
        unsigned long long first = args->pivot;
        for (unsigned long long rows = 0ULL; (first > *from) && (rows < (args->pivot - *from)); first -= 1ULL)
        {
            rows += EMBED_CALL(pages_rows_get, PagesCtx, .lines_read = &lines, .at = first - 1ULL - *from,
                               .width = args->width);
        }
        unsigned long long end = args->pivot;
        for (unsigned long long rows = 0ULL; (end < *to) && (rows < (*to - args->pivot)); end += 1ULL)
        {
            rows += EMBED_CALL(pages_rows_get, PagesCtx, .lines_read = &lines, .at = end - *from, .width = args->width);
        }
        *from = first;
        *to = end;
    }
    if (about)
    {
        EMBED_CALL(file_paging_lines_free, FilePagingLinesCfg, .lines = &lines);
    }
}

// the lines of `one` from `*from` to before `*to`, a step toward the ends of the page's lines. The step is below them
// where `below` is 1, and above where it is 0. The code trims them to those from the page's side that
// CLI_PAGE_REMAINDER_BYTES of their bytes reach. A line cut after `cut` characters counts no more than those. Where the
// view moves and wraps at `width` characters, they fill the rows placed, a line as many rows as its characters fill.
// The step is one line at the least, and stays as placed where the code cannot read the lines whole
EMBED_INLINE void pages_step_trim(const PagesCtx *args)
{
    unsigned long long *from = args->from_pointer;
    unsigned long long *to = args->to_pointer;
    FilePageLines lines;
    const unsigned long long required = *to - *from;
    if ((required != 0ULL) &&
        EMBED_CALL(pages_positioned_read, PagesCtx, .one = args->one, .from = *from, .to = *to, .lines = &lines))
    {
        const int by_rows = args->moving && (args->width != 0ULL);
        unsigned long long reserved = 0ULL;
        unsigned long long bytes = 0ULL;
        unsigned long long rows = 0ULL;
        while ((reserved < required) &&
               ((reserved == 0ULL) || ((bytes < CLI_PAGE_REMAINDER_BYTES) && (!by_rows || (rows < required)))))
        {
            const unsigned long long at = args->below ? reserved : (required - 1ULL - reserved);
            bytes += ((args->cut != 0ULL) && (args->cut < lines.length[at])) ? args->cut : lines.length[at];
            rows += by_rows ? EMBED_CALL(pages_rows_get, PagesCtx, .lines_read = &lines, .at = at, .width = args->width)
                            : 1ULL;
            reserved += 1ULL;
        }
        *to = args->below ? (*from + reserved) : *to;
        *from = args->below ? *from : (*to - reserved);
    }
    if (required != 0ULL)
    {
        EMBED_CALL(file_paging_lines_free, FilePagingLinesCfg, .lines = &lines);
    }
}

// a moving view of `one`, reported at `last` before, placed in a text of `total` lines and cut at its reach. Where the
// page's lines meet the rows it needs, the code takes its rows now and a report later. Where the report follows it,
// that is as far on its way as it went since `last`. About those rows go EDGE lines and a SPREADth of that step, no
// more than the lines that a step reads on either side. The answer is a step of lines past the page's lines on the side
// that it goes. That is once those rows come within ADJACENT lines of their end, or past it, else nothing
//
// Where they do not meet, as for a view that jumped away, the answer is those rows alone. Where the view went farther
// than its rows, those are only the rows of where it will be. It saves half of SAVED lines on either side of its rows,
// and every line in its answer. For a view that wraps, the answer is the lines that its rows take of those about them.
// A step is as many lines as fill its rows and CLI_PAGE_REMAINDER_BYTES of their bytes reach
EMBED_INLINE CliPagesPositioned pages_move_position(const PagesCtx *args)
{
    const unsigned long long top = EMBED_CALL(pages_min, PagesCtx, .one_u64 = args->view->top,
                                              .other = (args->total != 0ULL) ? (args->total - 1ULL) : 0ULL);
    const unsigned long long down = (args->follows && (top > args->last)) ? (top - args->last) : 0ULL;
    const unsigned long long up = (args->follows && (top < args->last)) ? (args->last - top) : 0ULL;
    unsigned long long ahead;
    if (down != 0ULL)
    {
        ahead = top + down;
    }
    else if (top > up)
    {
        ahead = top - up;
    }
    else
    {
        ahead = 0ULL;
    }
    const int far = (down + up) > args->view->rows;
    const unsigned long long low = (far || (ahead < top)) ? ahead : top;
    const unsigned long long high = (far || (ahead > top)) ? ahead : top;
    const unsigned long long step =
        EMBED_CALL(pages_step, PagesCtx, .one_read = args->one, .total = args->total, .cut = args->view->columns);
    const unsigned long long spread =
        CLI_PAGE_EDGE + EMBED_CALL(pages_min, PagesCtx, .one_u64 = (down + up) / CLI_PAGE_SPREAD, .other = step);
    const unsigned long long first =
        EMBED_CALL(pages_min, PagesCtx, .one_u64 = (low > spread) ? (low - spread) : 0ULL, .other = args->total);
    const unsigned long long end =
        EMBED_CALL(pages_min, PagesCtx, .one_u64 = args->total, .other = high + args->view->rows + spread);
    const int reaches = (args->view->cached_cut == 0ULL) || (args->view->cached_cut >= args->view->columns);
    const int meets = reaches && (args->view->cached_to > args->view->cached_from) &&
                      (args->view->cached_from <= end) && (args->view->cached_to >= first);
    const unsigned long long saved_from = (top > (CLI_PAGE_SAVED / 2ULL)) ? (top - (CLI_PAGE_SAVED / 2ULL)) : 0ULL;
    const unsigned long long saved_to = EMBED_CALL(pages_min, PagesCtx, .one_u64 = args->total,
                                                   .other = top + args->view->rows + (CLI_PAGE_SAVED / 2ULL));
    CliPagesPositioned positioned = {first, first, args->view->columns, saved_from, saved_to};
    const int below =
        (up == 0ULL) && (args->view->cached_to < args->total) && (args->view->cached_to < (end + CLI_PAGE_ADJACENT));
    const int above =
        (up != 0ULL) && (args->view->cached_from > 0ULL) && ((args->view->cached_from + CLI_PAGE_ADJACENT) > first);
    if (!meets)
    {
        positioned.to = end;
        positioned.save_from = first;
        positioned.save_to = end;
        EMBED_CALL(pages_rows_trim, PagesCtx, .one = args->one, .width = args->view->width, .pivot = low,
                   .from_pointer = &positioned.from, .to_pointer = &positioned.to);
    }
    else if (below || (args->view->cached_to < end))
    {
        positioned.from = args->view->cached_to;
        positioned.to =
            EMBED_CALL(pages_min, PagesCtx, .one_u64 = args->total,
                       .other = EMBED_CALL(pages_max, PagesCtx, .one_u64 = end, .other = args->view->cached_to + step));
        positioned.save_to = EMBED_CALL(pages_max, PagesCtx, .one_u64 = saved_to, .other = positioned.to);
        EMBED_CALL(pages_step_trim, PagesCtx, .one = args->one, .below = 1, .moving = 1, .cut = args->view->columns,
                   .width = args->view->width, .from_pointer = &positioned.from, .to_pointer = &positioned.to);
    }
    else if (above || (args->view->cached_from > first))
    {
        positioned.from =
            EMBED_CALL(pages_min, PagesCtx, .one_u64 = first,
                       .other = (args->view->cached_from > step) ? (args->view->cached_from - step) : 0ULL);
        positioned.to = args->view->cached_from;
        positioned.save_from = EMBED_CALL(pages_min, PagesCtx, .one_u64 = saved_from, .other = positioned.from);
        EMBED_CALL(pages_step_trim, PagesCtx, .one = args->one, .below = 0, .moving = 1, .cut = args->view->columns,
                   .width = args->view->width, .from_pointer = &positioned.from, .to_pointer = &positioned.to);
    }
    return positioned;
}

// a view of `one` at rest, a text of `total` lines, placed. Where the page does not hold its rows whole, the answer is
// its rows whole with EDGE about them. Then come the lines it wants below them, then above, a step at a time, and
// nothing where the page holds them all. It wants ADJACENT lines about its rows and the minimap's lines, within half of
// SAVED on either side of its rows. It saves those and every line within half of SAVED. Where it wraps, its rows are
// the lines that they take of those about them
//
// Its rows whole come from their first a step at a time. Each step is as many lines as CLI_PAGE_REMAINDER_BYTES of
// their bytes reach
EMBED_INLINE CliPagesPositioned pages_remainder_position(const PagesCtx *args)
{
    const unsigned long long top = EMBED_CALL(pages_min, PagesCtx, .one_u64 = args->view->top,
                                              .other = (args->total != 0ULL) ? (args->total - 1ULL) : 0ULL);
    const unsigned long long rows_end =
        EMBED_CALL(pages_min, PagesCtx, .one_u64 = args->total, .other = top + args->view->rows);
    const unsigned long long saved_from = (top > (CLI_PAGE_SAVED / 2ULL)) ? (top - (CLI_PAGE_SAVED / 2ULL)) : 0ULL;
    const unsigned long long saved_to =
        EMBED_CALL(pages_min, PagesCtx, .one_u64 = args->total, .other = rows_end + (CLI_PAGE_SAVED / 2ULL));
    const unsigned long long adjacent_from = (top > CLI_PAGE_ADJACENT) ? (top - CLI_PAGE_ADJACENT) : 0ULL;
    const unsigned long long want_from =
        EMBED_CALL(pages_max, PagesCtx,
                   .one_u64 = EMBED_CALL(pages_min, PagesCtx, .one_u64 = adjacent_from, .other = args->view->map_from),
                   .other = saved_from);
    const unsigned long long want_to =
        EMBED_CALL(pages_min, PagesCtx,
                   .one_u64 = EMBED_CALL(pages_max, PagesCtx, .one_u64 = rows_end + CLI_PAGE_ADJACENT,
                                         .other = args->view->map_to),
                   .other = saved_to);
    unsigned long long first = (top > CLI_PAGE_EDGE) ? (top - CLI_PAGE_EDGE) : 0ULL;
    unsigned long long end = EMBED_CALL(pages_min, PagesCtx, .one_u64 = args->total, .other = rows_end + CLI_PAGE_EDGE);
    EMBED_CALL(pages_rows_trim, PagesCtx, .one = args->one, .width = args->view->width, .pivot = top,
               .from_pointer = &first, .to_pointer = &end);
    const unsigned long long step =
        EMBED_CALL(pages_step, PagesCtx, .one_read = args->one, .total = args->total, .cut = 0ULL);
    CliPagesPositioned positioned = {first, first, 0ULL, saved_from, saved_to};
    if ((args->view->cached_cut != 0ULL) || (args->view->cached_from > first) || (args->view->cached_to <= first))
    {
        positioned.to = end;
        EMBED_CALL(pages_step_trim, PagesCtx, .one = args->one, .below = 1, .moving = 0, .cut = 0ULL, .width = 0ULL,
                   .from_pointer = &positioned.from, .to_pointer = &positioned.to);
    }
    else if (args->view->cached_to < end)
    {
        positioned.from = args->view->cached_to;
        positioned.to = end;
        EMBED_CALL(pages_step_trim, PagesCtx, .one = args->one, .below = 1, .moving = 0, .cut = 0ULL, .width = 0ULL,
                   .from_pointer = &positioned.from, .to_pointer = &positioned.to);
    }
    else if (args->view->cached_to < want_to)
    {
        positioned.from = args->view->cached_to;
        positioned.to = EMBED_CALL(pages_min, PagesCtx, .one_u64 = want_to, .other = args->view->cached_to + step);
        EMBED_CALL(pages_step_trim, PagesCtx, .one = args->one, .below = 1, .moving = 0, .cut = 0ULL,
                   .width = args->view->width, .from_pointer = &positioned.from, .to_pointer = &positioned.to);
    }
    else if (args->view->cached_from > want_from)
    {
        positioned.from = ((args->view->cached_from - want_from) > step) ? (args->view->cached_from - step) : want_from;
        positioned.to = args->view->cached_from;
        EMBED_CALL(pages_step_trim, PagesCtx, .one = args->one, .below = 0, .moving = 0, .cut = 0ULL,
                   .width = args->view->width, .from_pointer = &positioned.from, .to_pointer = &positioned.to);
    }
    return positioned;
}

static int cli_pages_on_view_run(const CliPagesViewCfg *args)
{
    CliPagesPositioned *positioned = args->positioned;
    char why[NAME_MAX_LEN];
    VerbaLinea err_msg = {why, EMBED_SIZEOF(why), 0ULL};
    CliPaged *const one =
        EMBED_CALL(cli_pages_err_msg_internal.paged_get, CliPagesErrMsgCtx, .key = args->key, .err_msg = &err_msg);
    if (one != EMBED_NULL)
    {
        int done = 0;
        const unsigned long long total =
            EMBED_CALL(file_paging_total, FilePagingCfg, .paged = &one->paged, .done = &done);
        const unsigned long long now = clock_milliseconds();
        const int follows = one->viewed && ((now - one->view_at) <= CLI_PAGE_STILL);
        const int rests = !follows || (args->view->top == one->view_top);
        *positioned =
            rests ? EMBED_CALL(pages_remainder_position, PagesCtx, .one = one, .view = args->view, .total = total)
                  : EMBED_CALL(pages_move_position, PagesCtx, .one = one, .view = args->view, .last = one->view_top,
                               .follows = follows, .total = total);
        one->viewed = 1;
        one->view_top = args->view->top;
        one->view_at = now;
    }
    return one != EMBED_NULL;
}

// One call of cli_pages_on_view as a job of the pages: its arguments, and its result as the job ends
typedef struct
{
    const CliPagesViewCfg *args;
    int result;
} CliPagesJobPagesOnView;

// the job of cli_pages_on_view, run by the thread that holds the claim of the pages
static void cli_pages_on_view_job(void *context)
{
    // Explicit cast reads the context as the call that the job runs
    CliPagesJobPagesOnView *const call = (CliPagesJobPagesOnView *)context;
    call->result = cli_pages_on_view_run(call->args);
}

int cli_pages_on_view(const CliPagesViewCfg *args)
{
    CliPagesJobPagesOnView call = {args, 0};
    cli_pages_run(cli_pages_on_view_job, &call);
    return call.result;
}

static void cli_pages_release_run(const CliPagesCfg *args)
{
    CliPaged *one = s_cli_paged;
    while ((one != EMBED_NULL) &&
           (!cellul.eq(&(CatenaFinitaCfg){.src = one->key, .other = args->key, .cap = POOL_BYTES})))
    {
        one = one->next;
    }
    if (one != EMBED_NULL)
    {
        EMBED_CALL(pages_let_go, PagesCtx, .one = one);
    }
}

// One call of cli_pages_release as a job of the pages: its arguments, and its result as the job ends
typedef struct
{
    const CliPagesCfg *args;
} CliPagesJobPagesRelease;

// the job of cli_pages_release, run by the thread that holds the claim of the pages
static void cli_pages_release_job(void *context)
{
    // Explicit cast reads the context as the call that the job runs
    const CliPagesJobPagesRelease *const call = (const CliPagesJobPagesRelease *)context;
    cli_pages_release_run(call->args);
}

void cli_pages_release(const CliPagesCfg *args)
{
    pages_taken_settled(args->key, 1);
    CliPagesJobPagesRelease call = {args};
    cli_pages_run(cli_pages_release_job, &call);
    cli_long_told();
}

// A paged text's edits written over its pieces, and its lines written since the code read the file. Also
// its matches, and the text saved to its file

// the max bytes of the matches that find writes
#define CLI_PAGE_FOUND (1u << 24u)

typedef struct
{
    const char *line;
    unsigned long long length;
    unsigned long long col;
    const Edit *edit;
    CliPaged *one;
    FilePageLines *lines_out;
    const FilePageLines *lines;
    unsigned char *storage;
    VerbaLinea *err_msg;
    unsigned long long from;
    unsigned long long to_value;
    unsigned long long head;
    const char *tail;
    unsigned long long tail_length;
    unsigned long long *put_at;
} PagesEditCtx;

// the byte a col counted in UTF-16 units falls at in `length` bytes of `line`, past its end for a col past it
EMBED_INLINE unsigned long long cli_byte_at(const PagesEditCtx *args)
{
    unsigned long long length = args->length;
    unsigned long long units = 0ULL;
    for (unsigned long long at = 0ULL; at < length;)
    {
        if (units >= args->col)
        {
            return at;
        }
        unsigned int character = 0u;
        at += EMBED_CALL(json_tree_length.lossy_character, JsonTreeLengthCfg,
                         .text_bytes = (const unsigned char *)args->line, .length = length, .at = at,
                         .character = &character);
        units += (character > 0xffffu) ? 2ULL : 1ULL;
    }
    return length;
}

// Where one edit of a put ends that takes the lines at `line` from its byte `col` on. It is `length`, or past the last
// line end within the bound of an edit. It is `col` where a line passes that bound
EMBED_INLINE unsigned long long cli_put_end(const PagesEditCtx *args)
{
    unsigned long long end = args->length;
    if ((end - args->col) > FILE_PAGE_PUT)
    {
        end = args->col + FILE_PAGE_PUT;
        while ((end > args->col) && (args->line[end - 1ULL] != '\n'))
        {
            end -= 1ULL;
        }
    }
    return end;
}

// The text of `edit`, between `head` bytes of the line at `line` and the rest of the line at `last`, put over the lines
// from `from` to before `to_value`. A cell takes the first line and the last line that this makes. The lines between
// them go from the text of the edit. A second copy of a long text can pass the room of the temporary tier. The put takes
// them as edits that follow one another. It goes in whole or not at all
EMBED_INLINE FilePageAnswer cli_lines_put(const PagesEditCtx *args)
{
    const char *const text = args->edit->text;
    const unsigned long long length = args->edit->length;
    const char *const newline = memor.chr(&(MemoriaCfg){.src = text, .val = '\n', .bytes = length});
    // the first line of the text with its line end, and where its last line starts. A text of one line is all head
    const unsigned long long opening = (newline != EMBED_NULL) ? ((unsigned long long)(newline - text) + 1ULL) : length;
    unsigned long long closing = length;
    while ((newline != EMBED_NULL) && (text[closing - 1ULL] != '\n'))
    {
        closing -= 1ULL;
    }
    // the two lines, the newline that ends the last one, and the byte a line reserves back for its terminator
    const unsigned long long size = args->head + opening + (length - closing) + args->tail_length + 2ULL;
    // two edits that follow one another have more bytes than the bound, and the first line and the last have one each
    const unsigned long long max = (2ULL * (length / FILE_PAGE_PUT)) + 4ULL;
    char *const cell = g_platform_guard->temporary_buf_alloc(size, g_editor_owner);
    FilePageEdit *const edit = g_platform_guard->temporary_buf_alloc(max * EMBED_SIZEOF(*edit), g_editor_owner);
    FilePageAnswer answer = ((cell != EMBED_NULL) && (edit != EMBED_NULL)) ? FILE_PAGE_DONE : FILE_PAGE_NO_ROOM;
    if (answer == FILE_PAGE_DONE)
    {
        VerbaLinea written = {cell, size, 0ULL};
        mmgr_line_put_n(&written, args->line, args->head);
        mmgr_line_put_n(&written, text, opening);
        const unsigned long long first = (newline != EMBED_NULL) ? written.at : 0ULL;
        mmgr_line_put_n(&written, text + closing, length - closing);
        mmgr_line_put_n(&written, args->tail, args->tail_length);
        mmgr_line_ch(&written, '\n');
        answer = mmgr_line_ok(&written) ? FILE_PAGE_DONE : FILE_PAGE_NO_ROOM;
        unsigned long long count = 0ULL;
        if (first != 0ULL)
        {
            edit[count] = (FilePageEdit){.from = args->from, .to = args->to_value, .text = cell, .size = first};
            count += 1ULL;
        }
        for (unsigned long long at = opening; (answer == FILE_PAGE_DONE) && (at < closing);)
        {
            const unsigned long long end =
                EMBED_CALL(cli_put_end, PagesEditCtx, .line = text, .length = closing, .col = at);
            answer = (end == at) ? FILE_PAGE_PUT_LARGER : FILE_PAGE_DONE;
            edit[count] =
                (FilePageEdit){.from = args->to_value, .to = args->to_value, .text = text + at, .size = end - at};
            count += 1ULL;
            at = end;
        }
        edit[count] = (FilePageEdit){.from = (count == 0ULL) ? args->from : args->to_value,
                                     .to = args->to_value,
                                     .text = cell + first,
                                     .size = written.at - first};
        count += 1ULL;
        if (answer == FILE_PAGE_DONE)
        {
            answer = EMBED_CALL(file_paging_put_each, FilePagingPutEachCfg, .paged = &args->one->paged, .edit = edit,
                                .count = count);
        }
    }
    g_platform_guard->buf_release(edit, g_editor_owner);
    g_platform_guard->buf_release(cell, g_editor_owner);
    return answer;
}

// The text of `edit` that the shadow has already, put as cli_lines_put puts one. The code reads its first line and its
// last line, and writes them with the lines about them. The lines between go in as the pieces that they are
EMBED_INLINE FilePageAnswer cli_kept_put(const PagesEditCtx *args)
{
    FilePaged *const paged = &args->one->paged;
    const unsigned long long length = args->edit->length;
    const unsigned long long at = args->edit->kept->at;
    unsigned long long runs = 0ULL;
    unsigned long long opening = 0ULL;
    unsigned long long closing = 0ULL;
    unsigned long long opening_at = at;
    unsigned long long closing_at = at;
    const unsigned long long max = file_paging_shadow_runs_max(
        &(FilePagingShadowCfg){.paged = paged, .at = at, .size = length, .table = args->edit->kept->table});
    FilePagePiece *const run = g_platform_guard->temporary_buf_alloc(max * EMBED_SIZEOF(*run), g_editor_owner);
    FilePageAnswer answer = (run != EMBED_NULL)
                                ? file_paging_shadow_runs(&(FilePagingShadowCfg){.paged = paged,
                                                                                 .at = at,
                                                                                 .table = args->edit->kept->table,
                                                                                 .run_max = max,
                                                                                 .opening_at = &opening_at,
                                                                                 .closing_at = &closing_at,
                                                                                 .size = length,
                                                                                 .run = run,
                                                                                 .runs = &runs,
                                                                                 .opening = &opening,
                                                                                 .closing = &closing})
                                : FILE_PAGE_NO_ROOM;
    // the first line and the last line, as cli_lines_put has them
    const unsigned long long last = length - closing;
    const unsigned long long size = args->head + opening + last + args->tail_length + 1ULL;
    char *const cell =
        (answer == FILE_PAGE_DONE) ? g_platform_guard->temporary_buf_alloc(size, g_editor_owner) : EMBED_NULL;
    answer = ((answer == FILE_PAGE_DONE) && (cell == EMBED_NULL)) ? FILE_PAGE_NO_ROOM : answer;
    if (answer == FILE_PAGE_DONE)
    {
        const unsigned long long first = args->head + opening;
        memor.cpy(&(MemoriaCfg){.dst = cell, .src = args->line, .bytes = args->head});
        memor.cpy(&(MemoriaCfg){.dst = cell + first + last, .src = args->tail, .bytes = args->tail_length});
        cell[size - 1ULL] = '\n';
        answer = file_paging_shadow_read(
            &(FilePagingShadowCfg){.paged = paged, .at = opening_at, .bytes = cell + args->head, .size = opening});
        answer = (answer == FILE_PAGE_DONE)
                     ? file_paging_shadow_read(&(FilePagingShadowCfg){
                           .paged = paged, .at = closing_at, .bytes = cell + first, .size = last})
                     : answer;
        // a text of one line is all head, with the tail after it on the same line
        const int lines = (opening != 0ULL) && (cell[first - 1ULL] == '\n');
        const unsigned long long ends = lines ? first : size;
        const FilePageEdit edit[3] = {
            {.from = args->from, .to = args->to_value, .text = cell, .size = ends},
            {.from = args->to_value, .to = args->to_value, .run = run, .runs = runs},
            {.from = args->to_value, .to = args->to_value, .text = cell + ends, .size = size - ends}};
        answer = (answer == FILE_PAGE_DONE) ? EMBED_CALL(file_paging_put_each, FilePagingPutEachCfg, .paged = paged,
                                                         .edit = edit, .count = lines ? 3ULL : 1ULL)
                                            : answer;
    }
    g_platform_guard->buf_release(cell, g_editor_owner);
    g_platform_guard->buf_release(run, g_editor_owner);
    return answer;
}

// one edit written over the text: 1, or 0 with why given. The code reads the first line and the last line that it
// reaches into `lines`, and not those between them. It keeps the head of the first and the tail of the last about its
// text, and puts those lines in their place (cli_lines_put)
EMBED_INLINE int cli_edit_write(const PagesEditCtx *args)
{
    CliPaged *one = args->one;
    FilePageLines *lines = args->lines_out;
    VerbaLinea *err_msg = args->err_msg;
    const unsigned long long from = args->edit->from.line;
    const unsigned long long reach = args->edit->to.line + 1ULL;
    if (reach <= from)
    {
        return EMBED_CALL(cli_pages_answer_internal.page_answered, CliPagesAnswerCtx, .answer = FILE_PAGE_PAST_TEXT,
                          .one = one, .line = args->edit->to.line, .err_msg = err_msg);
    }
    const unsigned long long ends = ((reach - from) > 1ULL) ? 2ULL : 1ULL;
    const FilePageRange range[2] = {{from, from + 1ULL}, {reach - 1ULL, reach}};
    const FilePageAnswer read = EMBED_CALL(file_paging_ranges_get, FilePagingRangesCfg, .paged = &one->paged,
                                           .range = range, .count = ends, .lines = lines);
    if (!EMBED_CALL(cli_pages_answer_internal.page_answered, CliPagesAnswerCtx, .answer = read, .one = one,
                    .line = from, .err_msg = err_msg))
    {
        return 0;
    }
    if (lines->full)
    {
        mmgr_line_put(err_msg, command_line_message("pages-edit.lines-edit-reaches-more"));
        return 0;
    }
    if (lines->count != ends)
    {
        return EMBED_CALL(cli_pages_answer_internal.page_answered, CliPagesAnswerCtx, .answer = FILE_PAGE_PAST_TEXT,
                          .one = one, .line = args->edit->to.line, .err_msg = err_msg);
    }
    const char *const first = lines->text + lines->start[0];
    const unsigned long long first_length = lines->length[0];
    const char *const last = lines->text + lines->start[lines->count - 1ULL];
    const unsigned long long last_length = lines->length[lines->count - 1ULL];
    const unsigned long long head =
        EMBED_CALL(cli_byte_at, PagesEditCtx, .line = first, .length = first_length, .col = args->edit->from.col);
    const unsigned long long tail =
        EMBED_CALL(cli_byte_at, PagesEditCtx, .line = last, .length = last_length, .col = args->edit->to.col);
    // the put goes after the bytes of the shadow, and the text of the edit is there in one run after the head
    const unsigned long long put_at = one->paged.shadow_used + head;
    const PagesEditCtx lines_put = {.one = one,
                                    .edit = args->edit,
                                    .line = first,
                                    .head = head,
                                    .tail = last + tail,
                                    .tail_length = last_length - tail,
                                    .from = from,
                                    .to_value = reach};
    const FilePageAnswer put = (args->edit->kept != EMBED_NULL) ? cli_kept_put(&lines_put) : cli_lines_put(&lines_put);
    if ((put == FILE_PAGE_DONE) && (args->put_at != EMBED_NULL))
    {
        *args->put_at = put_at;
    }
    if (put == FILE_PAGE_DONE)
    {
        const CliPagesEdit listed = {from, reach, cli_pages_edit_lines(args->edit) + 1ULL};
        cli_pages_edit_listed(&one->followed.edits, &listed);
        one->followed.changes += 1ULL;
        one->followed.told = 1;
    }
    return EMBED_CALL(cli_pages_answer_internal.page_answered, CliPagesAnswerCtx, .answer = put, .one = one,
                      .err_msg = err_msg);
}

static int cli_pages_edit_run(const CliPagesOutErrMsgCfg *args)
{
    CliPaged *const one =
        EMBED_CALL(cli_pages_err_msg_internal.paged_get, CliPagesErrMsgCtx, .key = args->key, .err_msg = args->err_msg);
    if ((one != EMBED_NULL) &&
        !EMBED_CALL(cli_pages_answer_internal.page_answered, CliPagesAnswerCtx,
                    .answer = EMBED_CALL(file_saving_edit, FileSavingCfg, .saving = &one->saving), .one = one,
                    .path = one->saving.file, .err_msg = args->err_msg))
    {
        return 0;
    }
    FilePageLines lines = {.owner = g_editor_owner};
    int written = one != EMBED_NULL;
    const int done = written;
    for (unsigned int change = 0u; written && (change < args->count_u32); change += 1u)
    {
        unsigned int at = args->edits[change];
        while (written && (at > 0u))
        {
            written = EMBED_CALL(cli_edit_write, PagesEditCtx, .one = one, .edit = &args->changes[change][at - 1u],
                                 .lines_out = &lines, .put_at = args->put_at, .err_msg = args->err_msg);
            at -= 1u;
        }
    }
    if (written)
    {
        EMBED_CALL(cli_pages_one_internal.page_shape_write, CliPagesOneCtx, .one = one, .out = args->out);
    }
    if (done)
    {
        EMBED_CALL(file_paging_lines_free, FilePagingLinesCfg, .lines = &lines);
    }
    return written;
}

// One call of cli_pages_edit as a job of the pages: its arguments, and its result as the job ends
typedef struct
{
    const CliPagesOutErrMsgCfg *args;
    int result;
} CliPagesJobPagesEdit;

// the job of cli_pages_edit, run by the thread that holds the claim of the pages
static void cli_pages_edit_job(void *context)
{
    // Explicit cast reads the context as the call that the job runs
    CliPagesJobPagesEdit *const call = (CliPagesJobPagesEdit *)context;
    call->result = cli_pages_edit_run(call->args);
}

int cli_pages_edit(const CliPagesOutErrMsgCfg *args)
{
    CliPagesJobPagesEdit call = {args, 0};
    cli_pages_run(cli_pages_edit_job, &call);
    cli_long_told();
    return call.result;
}

// one call of cli_pages_undo_put as a job of the pages, with its result as the job ends
typedef struct
{
    const CliPagesUndoCfg *args;
    int result;
} CliPagesJobPagesUndo;

// the job of cli_pages_undo_put, run by the thread that holds the claim of the pages
static void cli_pages_undo_put_job(void *context)
{
    // Explicit cast reads the context as the call that the job runs
    CliPagesJobPagesUndo *const call = (CliPagesJobPagesUndo *)context;
    char why[ERR_MSG_MAX_LEN];
    VerbaLinea err_msg = {why, EMBED_SIZEOF(why), 0ULL};
    CliPaged *const one = EMBED_CALL(cli_pages_err_msg_internal.paged_get, CliPagesErrMsgCtx, .key = call->args->key,
                                     .err_msg = &err_msg);
    call->result =
        (one != EMBED_NULL) &&
        (file_paging_shadow_put(&(FilePagingShadowCfg){
             .paged = &one->paged, .text = call->args->text, .size = call->args->size, .at_out = call->args->at_out}) ==
         FILE_PAGE_DONE);
}

int cli_pages_undo_put(const CliPagesUndoCfg *args)
{
    CliPagesJobPagesUndo call = {args, 0};
    cli_pages_run(cli_pages_undo_put_job, &call);
    return call.result;
}

// one call of cli_pages_undo_table_put as a job of the pages, with the byte of the table as the job ends
typedef struct
{
    const CliPagesUndoCfg *args;
    unsigned long long at;
} CliPagesJobPagesTable;

// the job of cli_pages_undo_table_put, run by the thread that holds the claim of the pages
static void cli_pages_undo_table_put_job(void *context)
{
    // Explicit cast reads the context as the call that the job runs
    CliPagesJobPagesTable *const call = (CliPagesJobPagesTable *)context;
    char why[ERR_MSG_MAX_LEN];
    VerbaLinea err_msg = {why, EMBED_SIZEOF(why), 0ULL};
    CliPaged *const one = EMBED_CALL(cli_pages_err_msg_internal.paged_get, CliPagesErrMsgCtx, .key = call->args->key,
                                     .err_msg = &err_msg);
    if (one != EMBED_NULL)
    {
        call->at = file_paging_table_put(
            &(FilePagingTableCfg){.table = call->args->table, .paged = &one->paged, .owner = call->args->owner});
    }
}

unsigned long long cli_pages_undo_table_put(const CliPagesUndoCfg *args)
{
    CliPagesJobPagesTable call = {args, 0ULL};
    cli_pages_run(cli_pages_undo_table_put_job, &call);
    // a key with no text leaves the table its cell
    file_paging_table_free(&(FilePagingTableCfg){.table = args->table, .owner = args->owner});
    return call.at;
}

// The bytes from which a text on its way out is long. A shorter one goes to the shadow before the caller could see a
// worker end
#define CLI_PAGES_TAKEN_LONG (1ULL << 20u)

// one call of cli_pages_taken_begin as a job of the pages, with its answer as the job ends
typedef struct
{
    const CliPagesTakenCfg *args;
    PagesTakenAnswer answer;
} CliPagesJobPagesTaken;

// The two ends of the span put into the shadow and into the table. They are its first line from its place on, and its
// last line up to its place. `lines` has the two. 1, or 0 where the shadow or the pool has no room
static int taken_ends_put(CliPaged *one, const CliPagesTakenCfg *args, const FilePageLines *lines)
{
    const unsigned long long tail = EMBED_CALL(cli_byte_at, PagesEditCtx, .line = lines->text + lines->start[1],
                                               .length = lines->length[1], .col = args->to.col);
    FilePageTable *const table = args->table;
    const char *const first = lines->text + lines->start[0];
    const char *const last = lines->text + lines->start[1];
    const unsigned long long from =
        EMBED_CALL(cli_byte_at, PagesEditCtx, .line = first, .length = lines->length[0], .col = args->from.col);
    if (args->ends != EMBED_NULL)
    {
        args->ends[0] = from;
        args->ends[1] = tail;
        return 1;
    }
    const unsigned long long opening = lines->length[0] - from;
    char *const cell = g_platform_guard->temporary_buf_alloc(opening + 1ULL, g_editor_owner);
    if (cell == EMBED_NULL)
    {
        return 0;
    }
    memor.cpy(&(MemoriaCfg){.dst = cell, .src = first + from, .bytes = opening});
    cell[opening] = '\n';
    *table = (FilePageTable){.at = FILE_PAGE_SCATTERED, .opened = 1, .opening = opening + 1ULL, .size = opening + 1ULL};
    table->tail = tail;
    const int put =
        (file_paging_shadow_put(&(FilePagingShadowCfg){
             .paged = &one->paged, .text = cell, .size = table->opening, .at_out = &table->opening_at}) ==
         FILE_PAGE_DONE) &&
        (file_paging_shadow_put(&(FilePagingShadowCfg){
             .paged = &one->paged, .text = last, .size = table->tail, .at_out = &table->tail_at}) == FILE_PAGE_DONE);
    g_platform_guard->buf_release(cell, g_editor_owner);
    return put;
}

// the job of cli_pages_taken_begin, run by the thread that holds the claim of the pages
static void cli_pages_taken_begin_job(void *context)
{
    // Explicit cast reads the context as the call that the job runs
    CliPagesJobPagesTaken *const call = (CliPagesJobPagesTaken *)context;
    const CliPagesTakenCfg *const args = call->args;
    char why[ERR_MSG_MAX_LEN];
    VerbaLinea err_msg = {why, EMBED_SIZEOF(why), 0ULL};
    CliPaged *const one =
        EMBED_CALL(cli_pages_err_msg_internal.paged_get, CliPagesErrMsgCtx, .key = args->key, .err_msg = &err_msg);
    // a copy needs the whole index, and a span with no line end in it has no whole line for a worker
    if ((one == EMBED_NULL) || (args->to.line <= args->from.line) || !EMBED_ATOMIC_LOAD(&one->paged.index.done) ||
        (EMBED_CALL(file_paging_reach, FilePagingReadCfg, .paged = &one->paged, .from = args->from.line,
                    .to = args->to.line + 1ULL) < CLI_PAGES_TAKEN_LONG) ||
        !file_saving_mark(one->paged.path, args->mark))
    {
        return;
    }
    FilePageLines lines = {.owner = g_editor_owner};
    const FilePageRange range[2] = {{args->from.line, args->from.line + 1ULL}, {args->to.line, args->to.line + 1ULL}};
    if ((EMBED_CALL(file_paging_ranges_get, FilePagingRangesCfg, .paged = &one->paged, .range = range, .count = 2ULL,
                    .lines = &lines) == FILE_PAGE_DONE) &&
        !lines.full && (lines.count == 2ULL))
    {
        call->answer = PAGES_TAKEN_UNWRITTEN;
        if (taken_ends_put(one, args, &lines) &&
            (EMBED_CALL(file_paging_copy, FilePagingCopyCfg, .paged_read = &one->paged, .copy = args->copy) ==
             FILE_PAGE_DONE))
        {
            EMBED_ATOMIC_STORE(args->reads, 1u);
            call->answer = PAGES_TAKEN_BEGUN;
        }
    }
    EMBED_CALL(file_paging_lines_free, FilePagingLinesCfg, .lines = &lines);
}

PagesTakenAnswer cli_pages_taken_begin(const CliPagesTakenCfg *args)
{
    CliPagesJobPagesTaken call = {args, PAGES_TAKEN_SHORT};
    cli_pages_run(cli_pages_taken_begin_job, &call);
    return call.answer;
}

unsigned long long cli_pages_edit_lines(const Edit *edit)
{
    return (edit->kept != EMBED_NULL) ? edit->kept->lines
                                      : EMBED_CALL(text_size_byte.count, TextSizeByteCfg, .text = edit->text,
                                                   .size = edit->length, .byte = '\n');
}

static int cli_pages_change_run(const CliPagesPathCfg *args)
{
    CliPaged *const one =
        EMBED_CALL(cli_pages_err_msg_internal.paged_get, CliPagesErrMsgCtx, .key = args->key, .err_msg = args->err_msg);
    if (one != EMBED_NULL)
    {
        const unsigned long long indexed = EMBED_CALL(file_paging_indexed, FilePagingCfg, .paged = &one->paged);
        unsigned long long at = 0ULL;
        unsigned int runs = 0u;
        mmgr_line_ch(args->out, '[');
        for (unsigned int index = 0u; index < one->paged.pieces; index += 1u)
        {
            FilePagePiece piece = {0};
            (void)g_platform_guard->movable_buf_read(
                &(CarcerMovableCfg){.cell = one->paged.piece,
                                    .offset = (embed_word)index * EMBED_SIZEOF(piece),
                                    .dst = &piece,
                                    .bytes = EMBED_SIZEOF(piece)});
            const unsigned long long count =
                EMBED_CALL(file_paging_piece_lines, FilePagingPieceCfg, .piece = &piece, .indexed = indexed);
            if (piece.written)
            {
                mmgr_line_put(args->out, (runs != 0u) ? ",[" : "[");
                mmgr_line_decimal(args->out, at, 0u);
                mmgr_line_ch(args->out, ',');
                mmgr_line_decimal(args->out, at + count, 0u);
                mmgr_line_ch(args->out, ']');
                runs += 1u;
            }
            at += count;
        }
        mmgr_line_ch(args->out, ']');
    }
    return one != EMBED_NULL;
}

// One call of cli_pages_change as a job of the pages: its arguments, and its result as the job ends
typedef struct
{
    const CliPagesPathCfg *args;
    int result;
} CliPagesJobPagesChange;

// the job of cli_pages_change, run by the thread that holds the claim of the pages
static void cli_pages_change_job(void *context)
{
    // Explicit cast reads the context as the call that the job runs
    CliPagesJobPagesChange *const call = (CliPagesJobPagesChange *)context;
    call->result = cli_pages_change_run(call->args);
}

int cli_pages_change(const CliPagesPathCfg *args)
{
    CliPagesJobPagesChange call = {args, 0};
    cli_pages_run(cli_pages_change_job, &call);
    return call.result;
}

// the bytes of a block's units, a unit for each byte of the lines read at max, rounded up to a whole word. The starts
// and lengths after the units begin on that word
EMBED_INLINE unsigned long long cli_block_unit_bytes(const PagesEditCtx *args)
{
    return ((args->lines->used * EMBED_SIZEOF(unsigned short)) + 7ULL) & ~7ULL;
}

// the bytes that a block of UTF-16 lines for find takes over the lines read. That is a unit for each byte at max. A
// character of one to three bytes is one unit, and one of four bytes is two. Also each line's start and length
EMBED_INLINE unsigned long long cli_block_bytes(const PagesEditCtx *args)
{
    const unsigned long long count = (args->lines->count < FILE_PAGE_BLOCK) ? args->lines->count : FILE_PAGE_BLOCK;
    return EMBED_CALL(cli_block_unit_bytes, PagesEditCtx, .lines = args->lines) +
           (2ULL * count * EMBED_SIZEOF(unsigned long long));
}

// the lines read made a block of UTF-16 lines for find, in `storage` of cli_block_bytes
EMBED_INLINE Lines cli_block_get(const PagesEditCtx *args)
{
    const FilePageLines *lines = args->lines;
    const unsigned long long count = (lines->count < FILE_PAGE_BLOCK) ? lines->count : FILE_PAGE_BLOCK;
    unsigned long long *const start =
        (unsigned long long *)(void *)(args->storage + EMBED_CALL(cli_block_unit_bytes, PagesEditCtx, .lines = lines));
    Lines block = {
        (unsigned short *)args->storage, lines->used, 0ULL, start, start + count, (unsigned int)count, 0u, 0};
    for (unsigned long long line = 0ULL; line < count; line += 1ULL)
    {
        const char *const text = lines->text + lines->start[line];
        const unsigned long long size = lines->length[line];
        block.start[block.lines] = block.used;
        for (unsigned long long at = 0ULL; at < size;)
        {
            unsigned int character = 0u;
            at += EMBED_CALL(json_tree_length.lossy_character, JsonTreeLengthCfg,
                             .text_bytes = (const unsigned char *)text, .length = size, .at = at,
                             .character = &character);
            const unsigned long long need = (character > 0xffffu) ? 2ULL : 1ULL;
            if ((block.used + need) > block.units_max)
            {
                block.full = 1;
                break;
            }
            // each unit of a character is below 2^16
            block.unit[block.used] =
                (unsigned short)((character > 0xffffu) ? (0xd800u + ((character - 0x10000u) >> 10u)) : character);
            if (need == 2ULL)
            {
                block.unit[block.used + 1ULL] = (unsigned short)(0xdc00u + ((character - 0x10000u) & 0x3ffu));
            }
            block.used += need;
        }
        block.length[block.lines] = block.used - block.start[block.lines];
        block.lines += 1u;
    }
    return block;
}

// The matches found so far: where the code writes them, the first line of the block, and how many
typedef struct
{
    VerbaLinea *out;
    unsigned long long from;
    unsigned long long found;
} CliPageFound;

static void cli_page_match(const Found3Cfg *args)
{
    CliPageFound *const found = (CliPageFound *)args->context;
    mmgr_line_put(found->out, (found->found != 0ULL) ? ",[" : "[");
    mmgr_line_decimal(found->out, found->from + args->line, 0u);
    mmgr_line_ch(found->out, ',');
    mmgr_line_decimal(found->out, args->from, 0u);
    mmgr_line_ch(found->out, ',');
    mmgr_line_decimal(found->out, args->to, 0u);
    mmgr_line_ch(found->out, ']');
    found->found += 1ULL;
}

// how the search of a block ended. AGAIN is a block too large for the cells, read again as half as many lines
typedef enum
{
    PAGES_BLOCK_SOUGHT,
    PAGES_BLOCK_AGAIN,
    PAGES_BLOCK_REFUSED
} PagesBlockSought;

// The lines of a block that the search reads: the place in the block of each, and the call that takes their matches
typedef struct
{
    const unsigned long long *line;
    const DocumentLinesCfg *find;
} PagesLinesSought;

// a match in the lines that the search read, given on with the place of its line in the block
static void pages_line_match(const Found3Cfg *args)
{
    // Explicit cast reads the context as the lines of the search
    const PagesLinesSought *const sought = (const PagesLinesSought *)args->context;
    EMBED_CALL(sought->find->each, Found3Cfg, .context = sought->find->context, .line = sought->line[args->line],
               .from = args->from, .to = args->to);
}

// The lines of `lines` searched, each made UTF-16 units. `each` takes the matches with `context`
static PagesBlockSought pages_lines_find(const FilePageLines *lines, unsigned long long *block_max,
                                         const DocumentLinesCfg *find)
{
    const int whole = (lines->used <= CLI_PAGE_FIND_TEXT) || (*block_max <= 1ULL);
    // the block's units and lines, a cell sized to the lines read, given back as the code searches the block
    unsigned char *const storage =
        whole ? g_platform_guard->temporary_buf_alloc(EMBED_CALL(cli_block_bytes, PagesEditCtx, .lines = lines),
                                                      g_editor_owner)
              : EMBED_NULL;
    if (storage == EMBED_NULL)
    {
        const int again = *block_max > 1ULL;
        *block_max /= again ? 2ULL : 1ULL;
        mmgr_line_put(find->err_msg, again ? "" : command_line_message("pages-edit.not-enough-memory-find-2"));
        return again ? PAGES_BLOCK_AGAIN : PAGES_BLOCK_REFUSED;
    }
    const Lines block = EMBED_CALL(cli_block_get, PagesEditCtx, .lines = lines, .storage = storage);
    const int done =
        EMBED_CALL(document_lines.find_each, DocumentLinesCfg, .lines = &block, .needle = find->needle,
                   .max = find->max, .each = find->each, .context = find->context, .err_msg = find->err_msg);
    g_platform_guard->buf_release(storage, g_editor_owner);
    return done ? PAGES_BLOCK_SOUGHT : PAGES_BLOCK_REFUSED;
}

// The lines read, searched with the call `find`, which has all but the lines. The sift of the bytes gives the lines
// that can hold a match, and the search reads those alone. `block_max` halves for a read AGAIN
static PagesBlockSought pages_block_find(const FilePageLines *lines, unsigned long long *block_max,
                                         const DocumentLinesCfg *find)
{
    // for each line with a hit: its place in the block, its start and its length. With no cell, the search reads each
    // line
    unsigned long long *const line = g_platform_guard->temporary_buf_alloc(
        3ULL * (lines->count + 1ULL) * EMBED_SIZEOF(unsigned long long), g_editor_owner);
    const unsigned long long hits =
        (line != EMBED_NULL) ? pages_hits_find(lines, find->needle, line) : PAGES_HITS_ALL;
    PagesBlockSought sought = PAGES_BLOCK_SOUGHT;
    if (hits == PAGES_HITS_ALL)
    {
        sought = pages_lines_find(lines, block_max, find);
    }
    else if (hits != 0ULL)
    {
        FilePageLines hit = {.start = line + hits, .length = line + (2ULL * hits), .count = hits, .text = lines->text};
        for (unsigned long long at = 0ULL; at < hits; at += 1ULL)
        {
            hit.start[at] = lines->start[line[at]];
            hit.length[at] = lines->length[line[at]];
            hit.used += hit.length[at];
        }
        PagesLinesSought lines_sought = {line, find};
        sought = pages_lines_find(&hit, block_max,
                                  &(DocumentLinesCfg){.needle = find->needle,
                                                      .max = find->max,
                                                      .each = pages_line_match,
                                                      .context = &lines_sought,
                                                      .err_msg = find->err_msg});
    }
    g_platform_guard->buf_release(line, g_editor_owner);
    return sought;
}

// the matches of a search on a worker so far, with the first line of the block
typedef struct
{
    unsigned long long (*match)[3];
    unsigned long long max;
    unsigned long long from;
    unsigned long long found;
} CliPagesCopyFound;

static void pages_copy_match(const Found3Cfg *args)
{
    // Explicit cast reads the context as the matches so far
    CliPagesCopyFound *const found = (CliPagesCopyFound *)args->context;
    if (found->found < found->max)
    {
        found->match[found->found][0] = found->from + args->line;
        found->match[found->found][1] = args->from;
        found->match[found->found][2] = args->to;
        found->found += 1ULL;
    }
}

void cli_pages_copy_find(const CliPagesCopyFindCfg *args)
{
    char why[ERR_MSG_MAX_LEN];
    VerbaLinea err_msg = {why, EMBED_SIZEOF(why), 0ULL};
    CliPagesCopyFound found = {args->match, args->max, 0ULL, 0ULL};
    FilePageLines lines = {.owner = g_editor_owner};
    unsigned long long block_max = FILE_PAGE_BLOCK;
    unsigned long long longer = 0ULL;
    int read = 1;
    while (read && (found.from < args->total) && (found.found < found.max))
    {
        unsigned long long to = found.from;
        read = (EMBED_ATOMIC_LOAD(args->stops) == 0u) &&
               (EMBED_CALL(file_paging_block_read, FilePagingBlockCfg, .paged = args->copy, .from = found.from,
                           .total = args->total, .block_max = &block_max, .to = &to, .line = &longer,
                           .lines = &lines) == FILE_PAGE_DONE) &&
               (to > found.from);
        if (!read)
        {
            break;
        }
        const PagesBlockSought sought = pages_block_find(&lines, &block_max,
                                                         &(DocumentLinesCfg){.needle = args->needle,
                                                                             .max = found.max - found.found,
                                                                             .each = pages_copy_match,
                                                                             .context = &found,
                                                                             .err_msg = &err_msg});
        read = sought != PAGES_BLOCK_REFUSED;
        found.from = (sought == PAGES_BLOCK_SOUGHT) ? to : found.from;
        // Explicit cast keeps the count, which `max` bounds below 2^32
        EMBED_ATOMIC_STORE(args->found, (unsigned int)found.found);
    }
    EMBED_CALL(file_paging_lines_free, FilePagingLinesCfg, .lines = &lines);
}

static int cli_pages_find_run(const CliPagesOutErrMsgNeedleCfg *args)
{
    const DocNeedle *needle = args->needle;
    unsigned long long max = args->max;
    VerbaLinea *err_msg = args->err_msg;
    CliPaged *const one =
        EMBED_CALL(cli_pages_err_msg_internal.paged_get, CliPagesErrMsgCtx, .key = args->key, .err_msg = err_msg);
    char *const found_text =
        (one != EMBED_NULL) ? g_platform_guard->temporary_buf_alloc(CLI_PAGE_FOUND, g_editor_owner) : EMBED_NULL;
    if ((one != EMBED_NULL) && (found_text == EMBED_NULL))
    {
        mmgr_line_put(err_msg, command_line_message("pages-edit.not-enough-memory-find"));
    }
    FilePageLines lines = {.owner = g_editor_owner};
    int read = found_text != EMBED_NULL;
    const int done = read;
    int whole = 0;
    const unsigned long long total =
        read ? EMBED_CALL(file_paging_total, FilePagingCfg, .paged = &one->paged, .done = &whole) : 0ULL;
    VerbaLinea written = {found_text, CLI_PAGE_FOUND, 0ULL};
    CliPageFound found = {&written, 0ULL, 0ULL};
    unsigned long long block_max = FILE_PAGE_BLOCK;
    for (unsigned long long from = 0ULL; read && (from < total) && (found.found < max);)
    {
        unsigned long long to = from;
        read = EMBED_CALL(cli_pages_lines_internal.page_block_read, CliPagesLinesCtx, .one = one, .from = from,
                          .total = total, .block_max = &block_max, .to = &to, .lines = &lines, .err_msg = err_msg);
        if (read)
        {
            found.from = from;
            const PagesBlockSought sought = pages_block_find(&lines, &block_max,
                                                             &(DocumentLinesCfg){.needle = needle,
                                                                                 .max = max - found.found,
                                                                                 .each = cli_page_match,
                                                                                 .context = &found,
                                                                                 .err_msg = err_msg});
            read = sought != PAGES_BLOCK_REFUSED;
            to = (sought == PAGES_BLOCK_AGAIN) ? from : to;
        }
        from = to;
    }
    if (read)
    {
        mmgr_line_ch(args->out, '[');
        mmgr_line_put_n(args->out, found_text, written.at);
        mmgr_line_ch(args->out, ']');
    }
    if (done)
    {
        EMBED_CALL(file_paging_lines_free, FilePagingLinesCfg, .lines = &lines);
    }
    g_platform_guard->buf_release(found_text, g_editor_owner);
    return read;
}

// One call of cli_pages_find as a job of the pages: its arguments, and its result as the job ends
typedef struct
{
    const CliPagesOutErrMsgNeedleCfg *args;
    int result;
} CliPagesJobPagesFind;

// the job of cli_pages_find, run by the thread that holds the claim of the pages
static void cli_pages_find_job(void *context)
{
    // Explicit cast reads the context as the call that the job runs
    CliPagesJobPagesFind *const call = (CliPagesJobPagesFind *)context;
    call->result = cli_pages_find_run(call->args);
}

int cli_pages_find(const CliPagesOutErrMsgNeedleCfg *args)
{
    CliPagesJobPagesFind call = {args, 0};
    cli_pages_run(cli_pages_find_job, &call);
    return call.result;
}

// A save of the text `key` begun, after the end of its save that goes on. 1, or 0 with the reason written
static int cli_pages_save_begin_run(const CliPagesPathCfg *args)
{
    CliPaged *const one =
        EMBED_CALL(cli_pages_err_msg_internal.paged_get, CliPagesErrMsgCtx, .key = args->key, .err_msg = args->err_msg);
    const int begun =
        (one != EMBED_NULL) &&
        EMBED_CALL(cli_pages_answer_internal.page_answered, CliPagesAnswerCtx,
                   .answer = EMBED_CALL(file_saving_begin, FileSavingCfg, .saving = &one->saving,
                                        .written = args->written, .taken = args->taken, .context = args->context),
                   .one = one, .err_msg = args->err_msg);
    if (begun)
    {
        one->followed.begun = one->followed.changes;
    }
    return begun;
}

// the lines that a difference reads at a time
#define CLI_PAGES_DIFFERENCE_LINES 1024ULL

// Two texts compared, the open text at 0 and the file on the disk at 1: each with its lines read last, and its total
typedef struct
{
    FilePaged *paged[2];
    FilePageLines lines[2];
    unsigned long long total[2];
} PagesCompared;

// `count` lines of each text read, the one from `at[0]` and the other from `at[1]`. The count that the two reads have,
// 0 where one fails
static unsigned long long compared_read(PagesCompared *compared, const unsigned long long at[2],
                                        unsigned long long count)
{
    unsigned long long read = count;
    for (unsigned int side = 0u; (read != 0ULL) && (side < 2u); side += 1u)
    {
        unsigned long long block = read;
        unsigned long long to = 0ULL;
        unsigned long long longer = 0ULL;
        const FilePageAnswer answer = EMBED_CALL(
            file_paging_block_read, FilePagingBlockCfg, .paged = compared->paged[side], .from = at[side],
            .total = at[side] + read, .block_max = &block, .to = &to, .line = &longer, .lines = &compared->lines[side]);
        read = (answer != FILE_PAGE_DONE)             ? 0ULL
               : (compared->lines[side].count < read) ? compared->lines[side].count
                                                      : read;
    }
    return read;
}

// whether the line `at` of the two reads has the same bytes
static int compared_same(const PagesCompared *compared, unsigned long long at)
{
    const FilePageLines *const one = &compared->lines[0];
    const FilePageLines *const other = &compared->lines[1];
    return (one->length[at] == other->length[at]) && (memor.cmp(&(MemoriaCfg){.src = one->text + one->start[at],
                                                                              .other = other->text + other->start[at],
                                                                              .bytes = one->length[at]}) == 0);
}

// The lines that the two texts share at their starts, and at their ends after those, into `first` and `suffix`. The
// last line of a text is at no start, as no newline ends it. 1, or 0 where a read fails
static int compared_ends(PagesCompared *compared, unsigned long long *first, unsigned long long *suffix)
{
    const unsigned long long least =
        (compared->total[0] < compared->total[1]) ? compared->total[0] : compared->total[1];
    int same = 1;
    while (same && ((*first + 1ULL) < least))
    {
        const unsigned long long rest = least - 1ULL - *first;
        const unsigned long long count =
            compared_read(compared, (const unsigned long long[2]){*first, *first},
                          (rest < CLI_PAGES_DIFFERENCE_LINES) ? rest : CLI_PAGES_DIFFERENCE_LINES);
        if (count == 0ULL)
        {
            return 0;
        }
        for (unsigned long long at = 0ULL; same && (at < count); at += 1ULL)
        {
            same = compared_same(compared, at);
            *first += same ? 1ULL : 0ULL;
        }
    }
    unsigned long long span = CLI_PAGES_DIFFERENCE_LINES;
    same = 1;
    while (same && ((*first + *suffix) < least))
    {
        const unsigned long long rest = least - *first - *suffix;
        span = (rest < span) ? rest : span;
        const unsigned long long count = compared_read(
            compared,
            (const unsigned long long[2]){compared->total[0] - *suffix - span, compared->total[1] - *suffix - span},
            span);
        if (count == 0ULL)
        {
            return 0;
        }
        if (count < span)
        {
            // a read cut short has not the lines at the end, and a smaller span has them
            span = count;
            continue;
        }
        for (unsigned long long at = span; same && (at > 0ULL); at -= 1ULL)
        {
            same = compared_same(compared, at - 1ULL);
            *suffix += same ? 1ULL : 0ULL;
        }
    }
    return 1;
}

// The lines of the file from `first` to before `last` into a cell of the difference. 1, or 0 where they do not fit
static int compared_text(PagesCompared *compared, const CliPagesDifferenceCfg *args, unsigned long long last)
{
    CliPagesDifference *const difference = args->difference;
    FilePaged *const file = compared->paged[1];
    const unsigned long long bytes =
        EMBED_CALL(file_paging_reach, FilePagingReadCfg, .paged = file, .from = difference->first, .to = last) +
        (last - difference->first) + 2ULL;
    char *const text =
        (bytes <= FILE_PAGE_PUT) ? g_platform_guard->temporary_buf_alloc(bytes, args->owner) : EMBED_NULL;
    if (text == EMBED_NULL)
    {
        return 0;
    }
    VerbaLinea line = {text, bytes, 0ULL};
    FilePageLines *const lines = &compared->lines[1];
    unsigned long long block = CLI_PAGES_DIFFERENCE_LINES;
    int read = 1;
    for (unsigned long long from = difference->first; read && (from < last);)
    {
        unsigned long long to = from;
        unsigned long long longer = 0ULL;
        read = EMBED_CALL(file_paging_block_read, FilePagingBlockCfg, .paged = file, .from = from, .total = last,
                          .block_max = &block, .to = &to, .line = &longer, .lines = lines) == FILE_PAGE_DONE;
        for (unsigned long long at = 0ULL; read && (at < lines->count); at += 1ULL)
        {
            mmgr_line_put_n(&line, lines->text + lines->start[at], lines->length[at]);
            if (difference->tail || ((from + at + 1ULL) < last))
            {
                mmgr_line_ch(&line, '\n');
            }
        }
        from = to;
    }
    if (!read || !mmgr_line_ok(&line))
    {
        g_platform_guard->buf_release(text, args->owner);
        return 0;
    }
    text[line.at] = '\0';
    difference->text = text;
    difference->length = line.at;
    return 1;
}

static int cli_pages_difference_run(const CliPagesDifferenceCfg *args)
{
    char why[ERR_MSG_MAX_LEN];
    VerbaLinea err_msg = {why, EMBED_SIZEOF(why), 0ULL};
    CliPaged *const one =
        EMBED_CALL(cli_pages_err_msg_internal.paged_get, CliPagesErrMsgCtx, .key = args->key, .err_msg = &err_msg);
    *args->difference = (CliPagesDifference){0};
    if (one == EMBED_NULL)
    {
        return 0;
    }
    EMBED_CALL(file_saving_ended, FileSavingCfg, .saving = &one->saving);
    FilePaged file;
    if (!one->saving.before || (EMBED_CALL(file_paging_open, FilePagingOpenCfg, .paged = &file, .path = args->path,
                                           .shadow = "", .owner = g_editor_owner) != FILE_PAGE_DONE))
    {
        return 0;
    }
    EMBED_CALL(file_paging_index_read, FilePagingCfg, .paged = &file);
    PagesCompared compared = {.paged = {&one->paged, &file},
                              .lines = {{.owner = g_editor_owner}, {.owner = g_editor_owner}}};
    int done[2] = {0, 0};
    for (unsigned int side = 0u; side < 2u; side += 1u)
    {
        compared.total[side] =
            EMBED_CALL(file_paging_total, FilePagingCfg, .paged = compared.paged[side], .done = &done[side]);
    }
    unsigned long long suffix = 0ULL;
    int read = done[0] && done[1] && compared_ends(&compared, &args->difference->first, &suffix);
    args->difference->last = compared.total[0] - suffix;
    args->difference->tail = suffix != 0ULL;
    const unsigned long long shared = args->difference->first + suffix;
    if (read && ((shared != compared.total[0]) || (shared != compared.total[1])))
    {
        read = compared_text(&compared, args, compared.total[1] - suffix);
    }
    EMBED_CALL(file_paging_lines_free, FilePagingLinesCfg, .lines = &compared.lines[0]);
    EMBED_CALL(file_paging_lines_free, FilePagingLinesCfg, .lines = &compared.lines[1]);
    EMBED_CALL(file_paging_close, FilePagingCfg, .paged = &file);
    return read;
}

// One call of cli_pages_difference as a job of the pages: its arguments, and its result as the job ends
typedef struct
{
    const CliPagesDifferenceCfg *args;
    int result;
} CliPagesJobPagesDifference;

// the job of cli_pages_difference, run by the thread that holds the claim of the pages
static void cli_pages_difference_job(void *context)
{
    // Explicit cast reads the context as the call that the job runs
    CliPagesJobPagesDifference *const call = (CliPagesJobPagesDifference *)context;
    call->result = cli_pages_difference_run(call->args);
}

int cli_pages_difference(const CliPagesDifferenceCfg *args)
{
    CliPagesJobPagesDifference call = {args, 0};
    pages_taken_settled(args->key, 0);
    cli_pages_run(cli_pages_difference_job, &call);
    return call.result;
}

// ---- a file that grows ----

// a text whose file grew, and the serial that it had then
typedef struct
{
    CliPaged *one;
    unsigned long long serial;
    const char *key;
    const char *path;
    int grown;
    int behind;
} CliPagesJobGrown;

// The new lines of a text listed for the tree, as one edit from the last line that it had. The file has them, and thus
// the text is as clean as before
static void cli_pages_grown_listed_job(void *context)
{
    // Explicit cast reads the context as the text that the job lists
    const CliPagesJobGrown *const call = (const CliPagesJobGrown *)context;
    CliPaged *const one = call->one;
    int whole = 0;
    if ((one->reserved == 0) || (one->followed.serial != call->serial) || (one->grown_from == 0ULL))
    {
        return;
    }
    const unsigned long long lines = EMBED_CALL(file_paging_total, FilePagingCfg, .paged = &one->paged, .done = &whole);
    const unsigned long long before = one->grown_from;
    one->grown_from = 0ULL;
    if (!whole || (lines < before))
    {
        return;
    }
    const CliPagesEdit listed = {before - 1ULL, before, lines - before + 1ULL};
    cli_pages_edit_listed(&one->followed.edits, &listed);
    one->followed.changes += 1ULL;
    one->followed.saved = one->followed.changes;
    one->followed.told = 1;
}

// the new bytes of a text read on its reader thread, and then its lines listed
static void cli_pages_grown_read(void *context)
{
    // Explicit cast reads the context as the text whose file grew
    CliPaged *const one = (CliPaged *)context;
    CliPagesJobGrown call = {.one = one, .serial = one->followed.serial};
    cli_index_read(&one->paged);
    cli_pages_run(cli_pages_grown_listed_job, &call);
    cli_long_told();
}

static void cli_pages_grown_job(void *context)
{
    // Explicit cast reads the context as the call that the job runs
    CliPagesJobGrown *const call = (CliPagesJobGrown *)context;
    char why[ERR_MSG_MAX_LEN];
    VerbaLinea err_msg = {why, EMBED_SIZEOF(why), 0ULL};
    CliPaged *const one =
        EMBED_CALL(cli_pages_err_msg_internal.paged_get, CliPagesErrMsgCtx, .key = call->key, .err_msg = &err_msg);
    if ((one == EMBED_NULL) || one->saving.before || (one->saving.state == FILE_SAVING_GOES_ON) ||
        (one->grown_from != 0ULL))
    {
        return;
    }
    // the marks come before the size, and a change between the two does not go past them
    unsigned long long mark = 0ULL;
    const unsigned long long stamp = cli_long_stamp(call->path);
    int whole = 0;
    const unsigned long long lines = EMBED_CALL(file_paging_total, FilePagingCfg, .paged = &one->paged, .done = &whole);
    const unsigned long long before = one->paged.index.read_to;
    if (!file_saving_mark(call->path, &mark) || !EMBED_CALL(file_paging_grown, FilePagingCfg, .paged = &one->paged))
    {
        return;
    }
    one->saving.mark = mark;
    one->followed.file_stamp = stamp;
    one->grown_from = lines;
    call->one = one;
    call->serial = one->followed.serial;
    call->grown = 1;
    one->reader = (Thread){cli_pages_grown_read, one};
    call->behind = ((one->paged.size - before) > FILE_PAGE_CHUNK) &&
                   EMBED_CALL(thread_internal.thread_start, ThreadCtx, .thread = &one->reader);
    if (!call->behind)
    {
        cli_index_read(&one->paged);
        cli_pages_grown_listed_job(call);
    }
}

int cli_pages_grown(const char *key, const char *path)
{
    CliPagesJobGrown call = {.key = key, .path = path};
    cli_pages_run(cli_pages_grown_job, &call);
    if (call.grown && !call.behind)
    {
        cli_long_told();
    }
    return call.grown;
}

// the reason of the refused save of the text `one`, with the reason of the system where a move of a file failed
static void pages_save_refused(const CliPaged *one, VerbaLinea *err_msg)
{
    const FileSaving *const saving = &one->saving;
    char next[PLATFORM_PATH_BYTES];
    const int beside = (saving->step == FILE_SAVING_STEP_WRITE) &&
                       EMBED_CALL(file_saving_adjacent, FileSavingPathCfg, .path = saving->file,
                                  .ending = CLI_PAGE_NEXT, .adjacent = next, .capacity = EMBED_SIZEOF(next));
    (void)EMBED_CALL(cli_pages_answer_internal.page_answered, CliPagesAnswerCtx, .answer = saving->answer, .one = one,
                     .path = beside ? next : saving->file, .err_msg = err_msg);
    if (saving->error != 0u)
    {
        EMBED_CALL(error_internal.system_reason, ErrorCtx, .error = saving->error, .err_msg = err_msg);
    }
}

// how the save of the text `key` stands, with its end run where its work ended. A read of an end clears it
static CliPagesSave cli_pages_save_state_run(const CliPagesPathCfg *args)
{
    static const CliPagesSave s_states[] = {[FILE_SAVING_NONE] = CLI_PAGES_SAVE_NONE,
                                            [FILE_SAVING_GOES_ON] = CLI_PAGES_SAVE_GOES_ON,
                                            [FILE_SAVING_DONE] = CLI_PAGES_SAVE_DONE,
                                            [FILE_SAVING_REFUSED] = CLI_PAGES_SAVE_REFUSED};
    CliPaged *const one =
        EMBED_CALL(cli_pages_err_msg_internal.paged_get, CliPagesErrMsgCtx, .key = args->key, .err_msg = args->err_msg);
    if (one == EMBED_NULL)
    {
        return CLI_PAGES_SAVE_NONE;
    }
    if ((one->saving.state == FILE_SAVING_GOES_ON) && pages_taken_reads(args->key))
    {
        // a search stops for the save, and its view begins it again after
        pages_sought_stopped(args->key);
        // the end of the save would take the file from under the worker that reads it
        return CLI_PAGES_SAVE_GOES_ON;
    }
    const FileSavingState state = EMBED_CALL(file_saving_state, FileSavingCfg, .saving = &one->saving);
    if (state == FILE_SAVING_REFUSED)
    {
        pages_save_refused(one, args->err_msg);
    }
    if (state == FILE_SAVING_DONE)
    {
        one->followed.file_stamp = cli_long_stamp(one->saving.file);
        one->followed.saved = one->followed.begun;
        one->followed.told = 1;
    }
    return s_states[state];
}

static int cli_pages_save_run(const CliPagesPathCfg *args)
{
    if (!cli_pages_save_begin_run(args))
    {
        return 0;
    }
    // the begin found the text, and it stays until this job ends
    CliPaged *const one =
        EMBED_CALL(cli_pages_err_msg_internal.paged_get, CliPagesErrMsgCtx, .key = args->key, .err_msg = args->err_msg);
    EMBED_CALL(file_saving_ended, FileSavingCfg, .saving = &one->saving);
    if (cli_pages_save_state_run(args) != CLI_PAGES_SAVE_DONE)
    {
        return 0;
    }
    EMBED_CALL(cli_pages_one_internal.page_shape_write, CliPagesOneCtx, .out = args->out, .one = one);
    return 1;
}

// One call of cli_pages_save as a job of the pages: its arguments, and its result as the job ends. `waits` is 1 where
// the job did nothing, as a worker must first end its reads
typedef struct
{
    const CliPagesPathCfg *args;
    int result;
    int waits;
} CliPagesJobPagesSave;

// the job of cli_pages_save, run by the thread that holds the claim of the pages
static void cli_pages_save_job(void *context)
{
    // Explicit cast reads the context as the call that the job runs
    CliPagesJobPagesSave *const call = (CliPagesJobPagesSave *)context;
    call->result = cli_pages_save_run(call->args);
}

int cli_pages_save(const CliPagesPathCfg *args)
{
    pages_taken_settled(args->key, 0);
    CliPagesJobPagesSave call = {args, 0, 0};
    cli_pages_run(cli_pages_save_job, &call);
    cli_long_told();
    return call.result;
}

// the job of cli_pages_save_begin, run by the thread that holds the claim of the pages
static void cli_pages_save_begin_job(void *context)
{
    // Explicit cast reads the context as the call that the job runs
    CliPagesJobPagesSave *const call = (CliPagesJobPagesSave *)context;
    // the begin ends the save before it, which puts a new file in the place of the one that a worker reads
    call->waits = 0;
    for (const CliPaged *one = s_cli_paged; one != EMBED_NULL; one = one->next)
    {
        call->waits = call->waits || ((one->saving.state == FILE_SAVING_GOES_ON) && pages_taken_reads(one->key));
    }
    call->result = !call->waits && cli_pages_save_begin_run(call->args);
}

int cli_pages_save_begin(const CliPagesPathCfg *args)
{
    CliPagesJobPagesSave call = {args, 0, 0};
    cli_pages_run(cli_pages_save_begin_job, &call);
    while (call.waits)
    {
        pages_taken_settled(EMBED_NULL, 0);
        cli_pages_run(cli_pages_save_begin_job, &call);
    }
    return call.result;
}

// One call of cli_pages_save_state as a job of the pages: its arguments, and its result as the job ends
typedef struct
{
    const CliPagesPathCfg *args;
    CliPagesSave result;
} CliPagesJobPagesSaveState;

// the job of cli_pages_save_state, run by the thread that holds the claim of the pages
static void cli_pages_save_state_job(void *context)
{
    // Explicit cast reads the context as the call that the job runs
    CliPagesJobPagesSaveState *const call = (CliPagesJobPagesSaveState *)context;
    call->result = cli_pages_save_state_run(call->args);
}

CliPagesSave cli_pages_save_state(const CliPagesPathCfg *args)
{
    CliPagesJobPagesSaveState call = {args, CLI_PAGES_SAVE_NONE};
    cli_pages_run(cli_pages_save_state_job, &call);
    if (call.result == CLI_PAGES_SAVE_DONE)
    {
        cli_long_told();
    }
    return call.result;
}

// the news of the text at `one` into `news`, with none of its edits
static void pages_news_put(const CliPaged *one, CliPagesNews *news)
{
    news->serial = one->followed.serial;
    news->closed = one->followed.closed;
    news->clean = one->followed.changes == one->followed.saved;
    news->base = one->followed.base;
    news->file_stamp = one->followed.file_stamp;
    news->edits.count = 0u;
    VerbaLinea line = {news->path, EMBED_SIZEOF(news->path), 0ULL};
    mmgr_line_put(&line, one->saving.file);
    (void)mmgr_line_finish(&line);
}

// the place of the text `serial`, open or closed, or EMBED_NULL where another text took it
static CliPaged *pages_serial_place(unsigned long long serial)
{
    for (unsigned int at = 0u; (serial != 0ULL) && (at < CLI_PAGED_MAX); at += 1u)
    {
        if (s_places[at].followed.serial == serial)
        {
            return &s_places[at];
        }
    }
    return EMBED_NULL;
}

// one index put for the open of its file as a job of the pages
typedef struct
{
    const char *full;
    unsigned long long stamp;
    const FilePageStarts *starts;
} CliPagesJobStarts;

static void cli_pages_starts_job(void *context)
{
    // Explicit cast reads the context as the index that the job puts
    const CliPagesJobStarts *const call = (const CliPagesJobStarts *)context;
    cli_pages_starts_put(call->full, call->stamp, call->starts);
}

void cli_pages_starts_walked(const char *full, unsigned long long stamp, const FilePageStarts *starts)
{
    CliPagesJobStarts call = {full, stamp, starts};
    cli_pages_run(cli_pages_starts_job, &call);
}

// one look for the open text of a file as a job of the pages
typedef struct
{
    const char *full;
    int found;
} CliPagesJobOpened;

static void cli_pages_opened_job(void *context)
{
    // Explicit cast reads the context as the look that the job runs
    CliPagesJobOpened *const call = (CliPagesJobOpened *)context;
    for (const CliPaged *one = s_cli_paged; (one != EMBED_NULL) && !call->found; one = one->next)
    {
        call->found =
            cellul.eq(&(CatenaFinitaCfg){.src = one->saving.file, .other = call->full, .cap = PLATFORM_PATH_BYTES});
    }
}

int cli_pages_opened(const char *full)
{
    CliPagesJobOpened call = {full, 0};
    cli_pages_run(cli_pages_opened_job, &call);
    return call.found;
}

// one look for news as a job of the pages: the serial that the text comes after, and whether one has any
typedef struct
{
    CliPagesNews *news;
    unsigned long long after;
    int found;
} CliPagesJobNews;

static void cli_pages_news_next_job(void *context)
{
    // Explicit cast reads the context as the look that the job runs
    CliPagesJobNews *const call = (CliPagesJobNews *)context;
    const CliPaged *next = EMBED_NULL;
    for (unsigned int at = 0u; at < CLI_PAGED_MAX; at += 1u)
    {
        const CliPaged *const one = &s_places[at];
        if (one->followed.told && (one->followed.serial > call->after) &&
            ((next == EMBED_NULL) || (one->followed.serial < next->followed.serial)))
        {
            next = one;
        }
    }
    call->found = next != EMBED_NULL;
    if (next != EMBED_NULL)
    {
        pages_news_put(next, call->news);
    }
}

int cli_pages_news_next(CliPagesNews *news, unsigned long long after)
{
    CliPagesJobNews call = {news, after, 0};
    cli_pages_run(cli_pages_news_next_job, &call);
    return call.found;
}

static void cli_pages_news_take_job(void *context)
{
    // Explicit cast reads the context as the take that the job runs
    CliPagesJobNews *const call = (CliPagesJobNews *)context;
    CliPaged *const one = pages_serial_place(call->news->serial);
    call->found = one != EMBED_NULL;
    if (one == EMBED_NULL)
    {
        return;
    }
    CliPagesFollowed *const followed = &one->followed;
    pages_news_put(one, call->news);
    memor.cpy(&(MemoriaCfg){
        .dst = &call->news->edits, .src = &followed->edits, .bytes = EMBED_SIZEOF(call->news->edits)});
    followed->edits.count = 0u;
    followed->base = 0ULL;
    followed->told = 0;
    followed->followed = !followed->closed;
}

int cli_pages_news_take(CliPagesNews *news)
{
    CliPagesJobNews call = {news, 0ULL, 0};
    cli_pages_run(cli_pages_news_take_job, &call);
    return call.found;
}

static void cli_pages_news_settled_job(void *context)
{
    // Explicit cast reads the context as the serial that the job settles
    CliPaged *const one = pages_serial_place(*(const unsigned long long *)context);
    if (one == EMBED_NULL)
    {
        return;
    }
    one->followed.told = 0;
    if (one->followed.changes == one->followed.saved)
    {
        one->followed.edits.count = 0u;
        one->followed.base = one->followed.file_stamp;
    }
}

void cli_pages_news_settled(unsigned long long serial)
{
    cli_pages_run(cli_pages_news_settled_job, &serial);
}

// the lines of `one` that `read` asks for put into its cell, until it has enough bytes
static CliPagesFollowAnswer pages_follow_lines(CliPaged *one, CliPagesFollowRead *read)
{
    int whole = 0;
    const unsigned long long total =
        EMBED_CALL(file_paging_total, FilePagingCfg, .paged = &one->paged, .done = &whole);
    const unsigned long long end = (read->to < total) ? read->to : total;
    const unsigned long long most = read->from + CLI_PAGES_FOLLOW_LINES;
    read->size = 0ULL;
    read->lines = 0ULL;
    read->longer = 0;
    read->ended = whole && (read->from >= total);
    VerbaLinea key = {read->key, EMBED_SIZEOF(read->key), 0ULL};
    mmgr_line_put(&key, one->key);
    (void)mmgr_line_finish(&key);
    if (!whole)
    {
        return CLI_PAGES_FOLLOW_INDEXES;
    }
    if (read->from >= end)
    {
        return CLI_PAGES_FOLLOW_READ;
    }
    FilePageLines lines = {.owner = g_editor_owner};
    const FilePageAnswer answer =
        EMBED_CALL(file_paging_lines_get, FilePagingReadCfg, .paged = &one->paged, .from = read->from,
                   .to = (most < end) ? most : end, .lines = &lines);
    const int longer = (answer == FILE_PAGE_LINE_LONGER) || ((answer == FILE_PAGE_DONE) && (lines.count == 0ULL));
    for (unsigned long long at = 0ULL;
         (answer == FILE_PAGE_DONE) && (at < lines.count) && (read->size < read->enough); at += 1ULL)
    {
        // the last line of a text has no line end
        const unsigned long long ends = ((read->from + at + 1ULL) < total) ? 1ULL : 0ULL;
        if ((read->size + lines.length[at] + ends) > read->capacity)
        {
            break;
        }
        memor.cpy(&(MemoriaCfg){.dst = read->text + read->size,
                                .src = lines.text + lines.start[at],
                                .bytes = (embed_word)lines.length[at]});
        read->size += lines.length[at];
        if (ends != 0ULL)
        {
            read->text[read->size] = '\n';
            read->size += 1ULL;
        }
        read->lines += 1ULL;
    }
    EMBED_CALL(file_paging_lines_free, FilePagingLinesCfg, .lines = &lines);
    if ((answer != FILE_PAGE_DONE) && !longer)
    {
        return CLI_PAGES_FOLLOW_GONE;
    }
    read->longer = read->lines == 0ULL;
    read->lines = read->longer ? 1ULL : read->lines;
    read->ended = (read->from + read->lines) >= total;
    return CLI_PAGES_FOLLOW_READ;
}

// One read of a text as a job of the pages, and its answer. The path of the file is there where no serial names it
typedef struct
{
    const char *path;
    CliPagesFollowRead *read;
    CliPagesFollowAnswer answer;
} CliPagesJobFollowRead;

static void cli_pages_follow_read_job(void *context)
{
    // Explicit cast reads the context as the read that the job runs
    CliPagesJobFollowRead *const call = (CliPagesJobFollowRead *)context;
    CliPaged *const one = pages_serial_place(call->read->serial);
    if ((one == EMBED_NULL) || one->followed.closed)
    {
        call->answer = CLI_PAGES_FOLLOW_GONE;
        return;
    }
    call->answer =
        (one->followed.edits.count != 0u) ? CLI_PAGES_FOLLOW_EDITED : pages_follow_lines(one, call->read);
}

CliPagesFollowAnswer cli_pages_follow_read(CliPagesFollowRead *read)
{
    CliPagesJobFollowRead call = {EMBED_NULL, read, CLI_PAGES_FOLLOW_GONE};
    cli_pages_run(cli_pages_follow_read_job, &call);
    return call.answer;
}

static void cli_pages_open_read_job(void *context)
{
    // Explicit cast reads the context as the read that the job runs
    CliPagesJobFollowRead *const call = (CliPagesJobFollowRead *)context;
    for (CliPaged *one = s_cli_paged; one != EMBED_NULL; one = one->next)
    {
        // a text with no edit has the lines of its file, and the file gives them with no wait for the index
        if ((one->followed.changes != 0ULL) &&
            cellul.eq(&(CatenaFinitaCfg){.src = one->saving.file, .other = call->path, .cap = POOL_BYTES}))
        {
            call->answer = pages_follow_lines(one, call->read);
            return;
        }
    }
}

int cli_pages_open_read(const char *path, CliPagesFollowRead *read)
{
    CliPagesJobFollowRead call = {path, read, CLI_PAGES_FOLLOW_GONE};
    cli_pages_run(cli_pages_open_read_job, &call);
    return call.answer == CLI_PAGES_FOLLOW_READ;
}

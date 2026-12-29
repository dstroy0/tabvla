// tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
// SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
// view_paste.c: the worker that reads a paste, and the runs of the shadow that it writes (view_paste.h)
#include "view_paste.h"

#include "base/job_ring/job_workers.h"
#include "base/pool/pool.h"
#include "memoria_operor/memoria_operor.h"
#include "pages.h"
#include "platform/platform.h"
#include "text/text.h"
#include "view_units.h"

// the bytes that go to the shadow in one job of the pages, and thus the longest that an edit waits for the paste
#define PASTE_PART (1ULL << 20u)

// the runs that the cell of the runs has room for at first. It doubles as it is full
#define PASTE_RUNS_FIRST 64u

// what the view tells the worker of a full cell
#define PASTE_WAITS 0u
#define PASTE_GOES 1u
#define PASTE_STOPS 2u

// The paste of the worker. The view alone reads and writes `taken` and the ticket. The words go between the two
// threads, and the wake moves at each change of the state and of the order. The rest is the worker's until the state
// tells of its end, and the view's after it
typedef struct
{
    int taken;
    embed_u32 ticket;
    embed_atomic_u32 state;
    embed_atomic_u32 order;
    embed_atomic_u32 parts;
    Wake wake;
    char key[NAME_MAX_LEN];
    int (*read)(const ClipboardEachCtx *args);
    void (*ended)(int passed);
    int direct;
    char *cell;
    unsigned long long at;
    ViewPasteStretch *run;
    unsigned int runs;
    unsigned int capacity;
    unsigned long long written;
    ViewPasteState failed;
} PasteGoing;
static PasteGoing s_paste = {.wake = WAKE_INIT};

// the unit of `parts`, which a word counts far past any clipboard
#define PASTE_COUNTED 1024ULL

static void paste_state_put(ViewPasteState state)
{
    // Explicit cast stores the state as its number
    EMBED_ATOMIC_STORE(&s_paste.state, (embed_u32)state);
    EMBED_CALL(wake_internal.wake_all, WakeCtx, .wake = &s_paste.wake);
}

static int paste_stops(void)
{
    return EMBED_ATOMIC_LOAD(&s_paste.order) == PASTE_STOPS;
}

// room for one run more: 1, or 0 where the pool has no cell for it
static int paste_run_room(void)
{
    if (s_paste.runs < s_paste.capacity)
    {
        return 1;
    }
    const unsigned int capacity = (s_paste.capacity == 0u) ? PASTE_RUNS_FIRST : (2u * s_paste.capacity);
    ViewPasteStretch *const grown =
        g_platform_guard->temporary_buf_alloc(capacity * EMBED_SIZEOF(*grown), g_views_owner);
    if (grown == EMBED_NULL)
    {
        return 0;
    }
    if (s_paste.run != EMBED_NULL)
    {
        memor.cpy(&(MemoriaCfg){.dst = grown, .src = s_paste.run, .bytes = s_paste.runs * EMBED_SIZEOF(*grown)});
    }
    g_platform_guard->buf_release(s_paste.run, g_views_owner);
    s_paste.run = grown;
    s_paste.capacity = capacity;
    return 1;
}

// `size` bytes at `text`, whole characters, put into the shadow and counted in the last run. They begin a next run
// where other bytes went to the shadow since the part before them
static int paste_part_put(const char *text, unsigned long long size)
{
    unsigned long long at = 0ULL;
    if (!cli_pages_undo_put(&(CliPagesUndoCfg){.key = s_paste.key, .text = text, .size = size, .at_out = &at}))
    {
        s_paste.failed = VIEW_PASTE_UNWRITTEN;
        return 0;
    }
    ViewPasteStretch *last = (s_paste.runs != 0u) ? &s_paste.run[s_paste.runs - 1u] : EMBED_NULL;
    if ((last == EMBED_NULL) || (at != (last->at + last->size)))
    {
        if (!paste_run_room())
        {
            s_paste.failed = VIEW_PASTE_NO_ROOM;
            return 0;
        }
        last = &s_paste.run[s_paste.runs];
        *last = (ViewPasteStretch){.at = at, .table = {.at = at}};
        s_paste.runs += 1u;
    }
    const unsigned long long lines =
        EMBED_CALL(text_size_byte.count, TextSizeByteCfg, .text = text, .size = size, .byte = '\n');
    unsigned long long start = size;
    while ((lines != 0ULL) && (text[start - 1ULL] != '\n'))
    {
        start -= 1ULL;
    }
    start = (lines != 0ULL) ? start : 0ULL;
    const unsigned long long units = view_text_units(text + start, size - start);
    last->units = (lines != 0ULL) ? units : (last->units + units);
    last->lines += lines;
    last->size += size;
    file_paging_table_text(
        &(FilePagingTableCfg){.table = &last->table, .text = text, .size = size, .owner = g_views_owner});
    s_paste.written += size;
    // Explicit cast takes the count, which a word has room for
    EMBED_ATOMIC_STORE(&s_paste.parts, (embed_u32)(s_paste.written / PASTE_COUNTED));
    return 1;
}

// `size` bytes at `text` put into the shadow a part at a time, each cut before a character. An edit of the user gets
// its turn at the pages between two parts
static int paste_put(const char *text, unsigned long long size)
{
    for (unsigned long long from = 0ULL; from < size;)
    {
        if (paste_stops())
        {
            return 0;
        }
        unsigned long long end = ((size - from) < PASTE_PART) ? size : (from + PASTE_PART);
        // A character has three bytes at most after its first. Past those, the bytes start no character, and the cut
        // can be at any of them. Explicit cast reads the char as its byte
        for (unsigned int back = 0u; (back < 3u) && (end < size) && (((unsigned char)text[end] & 0xc0u) == 0x80u);
             back += 1u)
        {
            end -= 1ULL;
        }
        if (!paste_part_put(text + from, end - from))
        {
            return 0;
        }
        from = end;
    }
    return 1;
}

// the full cell shown to the view, and its order waited for. 1 where the cell went to the shadow
static int paste_cell_long(void)
{
    paste_state_put(VIEW_PASTE_LONG);
    unsigned int seen = EMBED_CALL(wake_internal.wake_read, WakeCtx, .wake = &s_paste.wake);
    while (EMBED_ATOMIC_LOAD(&s_paste.order) == PASTE_WAITS)
    {
        EMBED_CALL(wake_internal.wake_wait_seen, WakeCtx, .wake = &s_paste.wake, .seen = seen);
        seen = EMBED_CALL(wake_internal.wake_read, WakeCtx, .wake = &s_paste.wake);
    }
    if (paste_stops())
    {
        return 0;
    }
    paste_state_put(VIEW_PASTE_GOES_ON);
    const int put = paste_put(s_paste.cell, s_paste.at);
    g_platform_guard->buf_release(s_paste.cell, g_views_owner);
    s_paste.cell = EMBED_NULL;
    return put;
}

// a piece of the clipboard put into the cell, or into the shadow after the cell was full
static int paste_piece(const ClipboardPiece *piece)
{
    if (paste_stops())
    {
        return 0;
    }
    if ((s_paste.cell != EMBED_NULL) && ((s_paste.at + piece->size) <= VIEW_PASTE_EDIT))
    {
        memor.cpy(&(MemoriaCfg){.dst = s_paste.cell + s_paste.at, .src = piece->bytes, .bytes = piece->size});
        s_paste.at += piece->size;
        return 1;
    }
    return ((s_paste.cell == EMBED_NULL) || paste_cell_long()) && paste_put(piece->bytes, piece->size);
}

// the table of each run put into the shadow, after the last part of the paste
static void paste_tables_put(void)
{
    for (unsigned int at = 0u; at < s_paste.runs; at += 1u)
    {
        ViewPasteStretch *const one = &s_paste.run[at];
        one->table_at = cli_pages_undo_table_put(
            &(CliPagesUndoCfg){.key = s_paste.key, .table = &one->table, .owner = g_views_owner});
    }
}

// the end of the reads told to the caller that asked for it
static void paste_read_ended(int passed)
{
    if (s_paste.ended != EMBED_NULL)
    {
        s_paste.ended(passed);
    }
}

// The paste read to its end. Where the pool closed first, the process ends, and the worker ends too
static int paste_ran(void *job)
{
    (void)job;
    PlatformPoolPass pass;
    if (!platform_pool_pass_entered(&pass))
    {
        paste_read_ended(0);
        paste_state_put(VIEW_PASTE_STOPPED);
        return 0;
    }
    s_paste.cell = s_paste.direct ? EMBED_NULL : g_platform_guard->temporary_buf_alloc(VIEW_PASTE_EDIT, g_views_owner);
    ViewPasteState state = VIEW_PASTE_NO_ROOM;
    if (s_paste.direct || (s_paste.cell != EMBED_NULL))
    {
        const int whole = s_paste.read(&(ClipboardEachCtx){.each = paste_piece});
        state = whole ? VIEW_PASTE_WHOLE : s_paste.failed;
        if (whole)
        {
            paste_tables_put();
        }
    }
    paste_read_ended(1);
    platform_pool_pass_left(&pass);
    paste_state_put(state);
    return 1;
}

static EmbedTicketRingSlot s_paste_jobs[2];
static JobWorkers s_paste_worker = JOB_WORKERS_INIT(paste_ran, s_paste_jobs, 1u);

ViewPasteState view_paste_begin(const ViewPasteCfg *args)
{
    if (s_paste.taken || (job_workers_started(&s_paste_worker, 1u) == 0u))
    {
        return VIEW_PASTE_NONE;
    }
    s_paste.taken = 1;
    (void)cellul.copy(&(CatenaFinitaCfg){.dst = s_paste.key, .src = args->key, .cap = NAME_MAX_LEN});
    s_paste.read = args->read;
    s_paste.ended = args->ended;
    s_paste.direct = args->direct;
    s_paste.cell = EMBED_NULL;
    s_paste.at = 0ULL;
    s_paste.run = EMBED_NULL;
    s_paste.runs = 0u;
    s_paste.capacity = 0u;
    s_paste.written = 0ULL;
    s_paste.failed = VIEW_PASTE_STOPPED;
    EMBED_ATOMIC_STORE(&s_paste.parts, 0u);
    EMBED_ATOMIC_STORE(&s_paste.order, args->direct ? PASTE_GOES : PASTE_WAITS);
    EMBED_ATOMIC_STORE(&s_paste.state, (embed_u32)(args->direct ? VIEW_PASTE_GOES_ON : VIEW_PASTE_FILLS));
    s_paste.ticket = job_workers_push(&s_paste_worker, &s_paste);
    unsigned int seen = EMBED_CALL(wake_internal.wake_read, WakeCtx, .wake = &s_paste.wake);
    while (view_paste_state() == VIEW_PASTE_FILLS)
    {
        EMBED_CALL(wake_internal.wake_wait_seen, WakeCtx, .wake = &s_paste.wake, .seen = seen);
        seen = EMBED_CALL(wake_internal.wake_read, WakeCtx, .wake = &s_paste.wake);
    }
    return view_paste_state();
}

static void paste_ordered(embed_u32 order)
{
    EMBED_ATOMIC_STORE(&s_paste.order, order);
    EMBED_CALL(wake_internal.wake_all, WakeCtx, .wake = &s_paste.wake);
}

void view_paste_go(void)
{
    // the state moves here too, and a step that comes before the worker woke sees a paste that goes on
    EMBED_ATOMIC_STORE(&s_paste.state, VIEW_PASTE_GOES_ON);
    paste_ordered(PASTE_GOES);
}

void view_paste_stop(void)
{
    paste_ordered(PASTE_STOPS);
}

ViewPasteState view_paste_state(void)
{
    // Explicit cast reads the number as the state that the worker stored
    return (ViewPasteState)EMBED_ATOMIC_LOAD(&s_paste.state);
}

unsigned long long view_paste_bytes(void)
{
    return (unsigned long long)EMBED_ATOMIC_LOAD(&s_paste.parts) * PASTE_COUNTED;
}

const char *view_paste_text(unsigned long long *size)
{
    *size = (s_paste.cell != EMBED_NULL) ? s_paste.at : 0ULL;
    return s_paste.cell;
}

const ViewPasteStretch *view_paste_runs(unsigned int *count)
{
    *count = s_paste.runs;
    return s_paste.run;
}

void view_paste_end(void)
{
    if (!s_paste.taken)
    {
        return;
    }
    view_paste_stop();
    job_workers_waited(&s_paste_worker, s_paste.ticket);
    // a paste that did not end has its tables still
    for (unsigned int at = 0u; at < s_paste.runs; at += 1u)
    {
        file_paging_table_free(&(FilePagingTableCfg){.table = &s_paste.run[at].table, .owner = g_views_owner});
    }
    s_paste.runs = 0u;
    g_platform_guard->buf_release(s_paste.cell, g_views_owner);
    g_platform_guard->buf_release(s_paste.run, g_views_owner);
    s_paste.cell = EMBED_NULL;
    s_paste.run = EMBED_NULL;
    EMBED_ATOMIC_STORE(&s_paste.state, VIEW_PASTE_NONE);
    s_paste.taken = 0;
}

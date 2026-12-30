// tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
// SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
// pages_taken.c: the worker that keeps the texts that edits take out of paged texts, and the places of its work
// (pages_taken.h)
#include "pages_taken.h"

#include "base/job_ring/job_workers.h"
#include "memoria_operor/memoria_operor.h"
#include "pages.h"
#include "platform/platform_internal.h"
#include "platform/platform_pool.h"
#include "text/file_paging/file_saving.h"
#include "text/json_tree/json_tree.h"

// the texts on their way at once. The caller keeps one more itself
#define TAKEN_GOING_SHIFT 3u
#define TAKEN_GOING (1u << TAKEN_GOING_SHIFT)
EMBED_STATIC_ASSERT(TAKEN_GOING == PAGES_TAKEN_PLACES, "a place for each text");

// the bit of a stand-in, which no byte of a file has
#define TAKEN_STANDS_IN (1ULL << 63u)

// The states of a text at `reads`. READS is from the copy of the pieces, under the claim of the pages, to the last read
// of the worker. REFUSED is a text that the shadow did not take, with its pieces still there for one more try
#define TAKEN_ENDED 0u
#define TAKEN_READS 1u
#define TAKEN_REFUSED 2u

// A text on its way. The views alone read and write `taken`, `told` and the ticket. The rest is the worker's while
// `reads` is TAKEN_READS. `head` is the table as the worker gets it, with the first line and the last one alone.
//
// `copies` is the call of a text for the clipboard, and EMBED_NULL for one that an edit takes out. Such a text has the
// lines from `from` to before `to`. `ends` has the bytes that it starts and ends at in the first and the last of them.
//
// `match` has the matches of a search, `match_bytes` of pages of the system with the query after the matches. It is
// EMBED_NULL for each other text. The worker writes the matches, and `found` then tells how many are whole
//
// `apart` is 1 for pieces that a worker of another file reads, which no ticket has
typedef struct
{
    int taken;
    int told;
    int apart;
    embed_atomic_u32 reads;
    embed_atomic_u32 stops;
    embed_u32 ticket;
    char key[NAME_MAX_LEN];
    unsigned long long stand_in;
    unsigned long long from;
    unsigned long long to;
    unsigned long long ends[2];
    PagesCopiedPut copies;
    unsigned long long (*match)[3];
    unsigned long long match_bytes;
    unsigned long long match_max;
    embed_atomic_u32 found;
    DocNeedle needle;
    FilePaged copy;
    FilePageTable head;
    unsigned long long mark;
    PagesTakenPlace place;
} PagesTaken;
static PagesTaken s_taken[TAKEN_GOING];

// the wake moves as a worker ends its reads
static Wake s_taken_wake = WAKE_INIT;

// the count of the stand-ins so far
static unsigned long long s_stand_ins;

// a part of the text put into the shadow as one job of the pages. An edit gets its turn between two parts
static FilePageAnswer taken_part_put(const FilePagingPartCfg *part)
{
    // Explicit cast reads the context as the text that the worker gave
    const PagesTaken *const one = (const PagesTaken *)part->context;
    if (EMBED_ATOMIC_LOAD(&one->stops) != 0u)
    {
        return FILE_PAGE_SHADOW_UNWRITTEN;
    }
    return cli_pages_undo_put(
               &(CliPagesUndoCfg){.key = one->key, .text = part->text, .size = part->size, .at_out = part->at_out})
               ? FILE_PAGE_DONE
               : FILE_PAGE_SHADOW_UNWRITTEN;
}

// the reads of the worker ended with the state `ended`, and the threads that wait for that told
static void taken_read(PagesTaken *one, unsigned int ended)
{
    EMBED_ATOMIC_STORE(&one->reads, ended);
    EMBED_CALL(wake_internal.wake_all, WakeCtx, .wake = &s_taken_wake);
}

// the lines that a copy reads at a time at first
#define TAKEN_BLOCK 16384ULL

// what ends a line on the clipboard of the system, and its bytes at most
#if defined(_WIN32)
#define TAKEN_LINE_END "\r\n"
#else
#define TAKEN_LINE_END "\n"
#endif
#define TAKEN_LINE_END_BYTES 2ULL

// The lines of a text for the clipboard put on `out`. A byte that starts no whole character goes as U+FFFD, as the
// view shows it. 1, or 0 where a read failed or the copy stopped
static int taken_lines_put(PagesTaken *one, VerbaLinea *out)
{
    FilePageLines lines = {.owner = g_editor_owner};
    unsigned long long block = TAKEN_BLOCK;
    unsigned long long longer = 0ULL;
    unsigned long long line = one->from;
    int read = 1;
    while (read && (line < one->to))
    {
        unsigned long long next = line;
        read =
            (EMBED_ATOMIC_LOAD(&one->stops) == 0u) &&
            (EMBED_CALL(file_paging_block_read, FilePagingBlockCfg, .paged = &one->copy, .from = line, .total = one->to,
                        .block_max = &block, .to = &next, .line = &longer, .lines = &lines) == FILE_PAGE_DONE) &&
            (lines.count != 0ULL);
        for (unsigned long long at = 0ULL; read && (at < lines.count); at += 1ULL)
        {
            const int last = (line + at) == (one->to - 1ULL);
            const unsigned long long length = lines.length[at];
            const unsigned long long start = ((line + at) == one->from) ? one->ends[0] : 0ULL;
            const unsigned long long end = (last && (one->ends[1] < length)) ? one->ends[1] : length;
            // Explicit cast reads the chars of the line as bytes
            EMBED_CALL(json_tree_length_out.lossy, JsonTreeLengthOutCfg, .out = out,
                       .text_bytes = (const unsigned char *)lines.text + lines.start[at] + start,
                       .length = (end > start) ? (end - start) : 0ULL);
            mmgr_line_put(out, last ? "" : TAKEN_LINE_END);
        }
        line += read ? lines.count : 0ULL;
    }
    EMBED_CALL(file_paging_lines_free, FilePagingLinesCfg, .lines = &lines);
    return read && mmgr_line_ok(out);
}

// The text of a copy made and given to the clipboard. It lies in pages of the system, as no cell of the pool takes a
// long one. The system gives memory to the bytes written alone. 1, or 0 where the clipboard did not get it
static int taken_copied(PagesTaken *one)
{
    // each byte takes three at most
    const unsigned long long bytes = (3ULL * EMBED_CALL(file_paging_reach, FilePagingReadCfg, .paged = &one->copy,
                                                        .from = one->from, .to = one->to)) +
                                     (TAKEN_LINE_END_BYTES * (one->to - one->from)) + 1ULL;
    char *const pages = (char *)platform_pages_mapped(bytes);
    if (pages == EMBED_NULL)
    {
        return 0;
    }
    VerbaLinea out = {pages, bytes, 0ULL};
    unsigned long long mark = 0ULL;
    // a file that changed as the worker read it has other lines, and a newer text can be on the clipboard by now
    const int put = taken_lines_put(one, &out) && file_saving_mark(one->copy.path, &mark) && (mark == one->mark) &&
                    (EMBED_ATOMIC_LOAD(&one->stops) == 0u) &&
                    one->copies(&(SizeTextCtx){.text = pages, .size = out.at});
    platform_pages_released(pages, bytes);
    return put;
}

// The table of the text made and put. A file that changed as the worker read it gives no table, as its lines are not
// the ones of the text. Where the pool closed first, the process ends, and the worker ends too
static int taken_ran(void *job)
{
    // Explicit cast reads the job as the text that the push gave
    PagesTaken *const one = (PagesTaken *)job;
    PlatformPoolPass pass;
    if (!platform_pool_pass_entered(&pass))
    {
        taken_read(one, TAKEN_ENDED);
        return 0;
    }
    if ((one->copies != EMBED_NULL) || (one->match != EMBED_NULL))
    {
        if (one->match != EMBED_NULL)
        {
            cli_pages_copy_find(&(CliPagesCopyFindCfg){.copy = &one->copy,
                                                       .total = one->to,
                                                       .needle = &one->needle,
                                                       .match = one->match,
                                                       .max = one->match_max,
                                                       .found = &one->found,
                                                       .stops = &one->stops});
        }
        else
        {
            one->place.copied = !taken_copied(one) && (EMBED_ATOMIC_LOAD(&one->stops) == 0u);
        }
        EMBED_CALL(file_paging_copy_free, FilePagingCopyCfg, .copy = &one->copy);
        platform_pool_pass_left(&pass);
        taken_read(one, TAKEN_ENDED);
        return 1;
    }
    FilePageTable table = one->head;
    const FilePageAnswer made = file_paging_table_lines(&(FilePagingSpanCfg){.table = &table,
                                                                             .copy = &one->copy,
                                                                             .from = one->from,
                                                                             .to = one->to,
                                                                             .put = taken_part_put,
                                                                             .context = one,
                                                                             .owner = g_editor_owner});
    unsigned long long mark = 0ULL;
    const int same = file_saving_mark(one->copy.path, &mark) && (mark == one->mark);
    if ((made == FILE_PAGE_DONE) && same)
    {
        one->place.size = table.size + table.tail;
        one->place.table =
            cli_pages_undo_table_put(&(CliPagesUndoCfg){.key = one->key, .table = &table, .owner = g_editor_owner});
    }
    file_paging_table_free(&(FilePagingTableCfg){.table = &table, .owner = g_editor_owner});
    // the pieces stay for one more try where the file still has the lines
    const int refused = (one->place.table == 0ULL) && same && (EMBED_ATOMIC_LOAD(&one->stops) == 0u);
    one->place.kept = refused;
    if (!refused)
    {
        EMBED_CALL(file_paging_copy_free, FilePagingCopyCfg, .copy = &one->copy);
    }
    platform_pool_pass_left(&pass);
    taken_read(one, refused ? TAKEN_REFUSED : TAKEN_ENDED);
    return 1;
}

static EmbedTicketRingSlot s_taken_jobs[TAKEN_GOING];
static JobWorkers s_taken_worker = JOB_WORKERS_INIT(taken_ran, s_taken_jobs, TAKEN_GOING_SHIFT);

static int taken_of(const PagesTaken *one, const char *key)
{
    return (key == EMBED_NULL) || cellul.eq(&(CatenaFinitaCfg){.src = one->key, .other = key, .cap = NAME_MAX_LEN});
}

// the workers of the texts. A cut has two texts, the one for the clipboard and the one for undo
#define TAKEN_WORKERS 2u

// the pages of a search taken, with its query after the room of its matches. 1, or 0 where the system gives none
static int taken_match_taken(PagesTaken *one, const PagesSoughtCfg *seeks)
{
    const unsigned long long room = seeks->max * EMBED_SIZEOF(*one->match);
    const unsigned long long query =
        cellul.len(&(CatenaFinitaCfg){.src = seeks->needle->query, .cap = POOL_BYTES}) + 1ULL;
    one->match_bytes = room + query;
    one->match_max = seeks->max;
    // Explicit cast reads the pages as the matches
    one->match = (unsigned long long (*)[3])platform_pages_mapped(one->match_bytes);
    if (one->match == EMBED_NULL)
    {
        return 0;
    }
    // Explicit cast reads the matches as the bytes that the query goes after
    char *const text = (char *)one->match + room;
    memor.cpy(&(MemoriaCfg){.dst = text, .src = seeks->needle->query, .bytes = query});
    one->needle = *seeks->needle;
    one->needle.query = text;
    EMBED_ATOMIC_STORE(&one->found, 0u);
    return 1;
}

// the pages of a search given back
static void taken_match_left(PagesTaken *one)
{
    if (one->match != EMBED_NULL)
    {
        platform_pages_released(one->match, one->match_bytes);
        one->match = EMBED_NULL;
    }
}

// The text of the span begun in a free place. `copies` is the call of the clipboard, and `seeks` is a search. Both are
// EMBED_NULL for a text of undo. With `apart`, the place gets no worker, and its number goes there
static PagesTakenAnswer taken_begun(const PagesTakenCfg *args, PagesCopiedPut copies, const PagesSoughtCfg *seeks,
                                    unsigned int *apart)
{
    if (job_workers_started(&s_taken_worker, TAKEN_WORKERS) == 0u)
    {
        return PAGES_TAKEN_SHORT;
    }
    PagesTaken *one = EMBED_NULL;
    for (unsigned int at = 0u; (one == EMBED_NULL) && (at < TAKEN_GOING); at += 1u)
    {
        one = s_taken[at].taken ? EMBED_NULL : &s_taken[at];
    }
    if (one == EMBED_NULL)
    {
        // each place has a text, and the caller keeps this one itself
        return PAGES_TAKEN_SHORT;
    }
    (void)cellul.copy(&(CatenaFinitaCfg){.dst = one->key, .src = args->key, .cap = NAME_MAX_LEN});
    one->head = (FilePageTable){0};
    one->told = 0;
    one->place = (PagesTakenPlace){0};
    one->copies = copies;
    if ((seeks != EMBED_NULL) && !taken_match_taken(one, seeks))
    {
        return PAGES_TAKEN_SHORT;
    }
    // these read whole lines, and put nothing into the shadow
    const int reads = (copies != EMBED_NULL) || (seeks != EMBED_NULL) || (apart != EMBED_NULL);
    one->apart = apart != EMBED_NULL;
    EMBED_ATOMIC_STORE(&one->stops, 0u);
    const PagesTakenAnswer answer = cli_pages_taken_begin(&(CliPagesTakenCfg){.key = one->key,
                                                                              .from = args->from,
                                                                              .to = args->to,
                                                                              .copy = &one->copy,
                                                                              .table = &one->head,
                                                                              .ends = reads ? one->ends : EMBED_NULL,
                                                                              .mark = &one->mark,
                                                                              .reads = &one->reads});
    if (answer != PAGES_TAKEN_BEGUN)
    {
        taken_match_left(one);
        return answer;
    }
    if (reads)
    {
        one->from = args->from.line;
        one->to = args->to.line + 1ULL;
        one->stand_in = 0ULL;
    }
    else
    {
        // the first line and the last one are in the shadow, and the worker takes the lines between them
        one->from = args->from.line + 1ULL;
        one->to = args->to.line;
        s_stand_ins += 1ULL;
        one->stand_in = TAKEN_STANDS_IN | s_stand_ins;
        one->place.stand_in = one->stand_in;
        *args->stand_in = one->stand_in;
    }
    one->taken = 1;
    if (apart != EMBED_NULL)
    {
        // Explicit cast takes the place, which is below the count of the places
        *apart = (unsigned int)(one - s_taken);
        return PAGES_TAKEN_BEGUN;
    }
    one->ticket = job_workers_push(&s_taken_worker, one);
    return PAGES_TAKEN_BEGUN;
}

PagesTakenAnswer pages_taken_begin(const PagesTakenCfg *args)
{
    return taken_begun(args, EMBED_NULL, EMBED_NULL, EMBED_NULL);
}

int pages_copied_begin(const PagesTakenCfg *args, PagesCopiedPut put)
{
    pages_copied_stopped();
    return taken_begun(args, put, EMBED_NULL, EMBED_NULL) == PAGES_TAKEN_BEGUN;
}

int pages_taken_stands_in(unsigned long long table)
{
    return (table & TAKEN_STANDS_IN) != 0ULL;
}

// the text forgotten after the wait for its worker, with the pieces that a refusal kept
static void taken_forgotten(PagesTaken *one)
{
    unsigned int seen = EMBED_CALL(wake_internal.wake_read, WakeCtx, .wake = &s_taken_wake);
    while (one->apart && (EMBED_ATOMIC_LOAD(&one->reads) == TAKEN_READS))
    {
        EMBED_CALL(wake_internal.wake_wait_seen, WakeCtx, .wake = &s_taken_wake, .seen = seen);
        seen = EMBED_CALL(wake_internal.wake_read, WakeCtx, .wake = &s_taken_wake);
    }
    if (!one->apart)
    {
        job_workers_waited(&s_taken_worker, one->ticket);
    }
    if (EMBED_ATOMIC_LOAD(&one->reads) == TAKEN_REFUSED)
    {
        EMBED_CALL(file_paging_copy_free, FilePagingCopyCfg, .copy = &one->copy);
        EMBED_ATOMIC_STORE(&one->reads, TAKEN_ENDED);
    }
    taken_match_left(one);
    one->taken = 0;
}

// the text of `stand_in`, or EMBED_NULL
static PagesTaken *taken_found(unsigned long long stand_in)
{
    PagesTaken *found = EMBED_NULL;
    for (unsigned int at = 0u; (found == EMBED_NULL) && (at < TAKEN_GOING); at += 1u)
    {
        found = (s_taken[at].taken && (s_taken[at].stand_in == stand_in)) ? &s_taken[at] : EMBED_NULL;
    }
    return found;
}

int pages_taken_waited(unsigned long long stand_in, PagesTakenPlace *place)
{
    PagesTaken *const one = taken_found(stand_in);
    if (one == EMBED_NULL)
    {
        return 0;
    }
    job_workers_waited(&s_taken_worker, one->ticket);
    if ((EMBED_ATOMIC_LOAD(&one->reads) == TAKEN_REFUSED) && (EMBED_ATOMIC_LOAD(&one->stops) == 0u))
    {
        // the shadow can have room again
        EMBED_ATOMIC_STORE(&one->reads, TAKEN_READS);
        one->ticket = job_workers_push(&s_taken_worker, one);
        job_workers_waited(&s_taken_worker, one->ticket);
    }
    *place = one->place;
    if (EMBED_ATOMIC_LOAD(&one->stops) != 0u)
    {
        // the pages let the text go, and no try can read its pieces
        place->kept = 0;
    }
    if (!place->kept)
    {
        taken_forgotten(one);
    }
    return 1;
}

int pages_taken_ended(char *key, PagesTakenPlace *place)
{
    for (unsigned int at = 0u; at < TAKEN_GOING; at += 1u)
    {
        PagesTaken *const one = &s_taken[at];
        const unsigned int reads = EMBED_ATOMIC_LOAD(&one->reads);
        if (one->taken && !one->told && (one->match == EMBED_NULL) && (reads != TAKEN_READS))
        {
            (void)cellul.copy(&(CatenaFinitaCfg){.dst = key, .src = one->key, .cap = NAME_MAX_LEN});
            *place = one->place;
            one->told = 1;
            if (reads == TAKEN_ENDED)
            {
                taken_forgotten(one);
            }
            return 1;
        }
    }
    return 0;
}

void pages_taken_dropped(unsigned long long stand_in)
{
    PagesTaken *const one = taken_found(stand_in);
    if (one != EMBED_NULL)
    {
        taken_forgotten(one);
    }
}

int pages_taken_unwritten(void)
{
    int unwritten = 0;
    for (unsigned int at = 0u; at < TAKEN_GOING; at += 1u)
    {
        unwritten = unwritten || (EMBED_ATOMIC_LOAD(&s_taken[at].reads) == TAKEN_REFUSED);
    }
    return unwritten;
}

int pages_taken_reads(const char *key)
{
    int reads = 0;
    for (unsigned int at = 0u; at < TAKEN_GOING; at += 1u)
    {
        reads = reads || ((EMBED_ATOMIC_LOAD(&s_taken[at].reads) == TAKEN_READS) && taken_of(&s_taken[at], key));
    }
    return reads;
}

void pages_taken_settled(const char *key, int stops)
{
    for (unsigned int at = 0u; at < TAKEN_GOING; at += 1u)
    {
        PagesTaken *const one = &s_taken[at];
        unsigned int seen = EMBED_CALL(wake_internal.wake_read, WakeCtx, .wake = &s_taken_wake);
        unsigned int reads = EMBED_ATOMIC_LOAD(&one->reads);
        // A copy goes on to its end, as the clipboard outlives the view. A search always stops, as it can begin again
        if ((stops || (one->match != EMBED_NULL)) && (reads != TAKEN_ENDED) && (one->copies == EMBED_NULL) &&
            taken_of(one, key))
        {
            EMBED_ATOMIC_STORE(&one->stops, 1u);
        }
        while ((reads == TAKEN_READS) && taken_of(one, key))
        {
            EMBED_CALL(wake_internal.wake_wait_seen, WakeCtx, .wake = &s_taken_wake, .seen = seen);
            seen = EMBED_CALL(wake_internal.wake_read, WakeCtx, .wake = &s_taken_wake);
            reads = EMBED_ATOMIC_LOAD(&one->reads);
        }
    }
}

void pages_taken_left(const char *key)
{
    for (unsigned int at = 0u; at < TAKEN_GOING; at += 1u)
    {
        PagesTaken *const one = &s_taken[at];
        if (one->taken && taken_of(one, key))
        {
            // the end of the program alone stops a copy
            EMBED_ATOMIC_STORE(&one->stops, ((one->copies == EMBED_NULL) || (key == EMBED_NULL)) ? 1u : 0u);
            taken_forgotten(one);
        }
    }
}

// the wait for each copy on its way, which first stops where `stops` is 1
static void taken_copies_settled(int stops)
{
    for (unsigned int at = 0u; at < TAKEN_GOING; at += 1u)
    {
        PagesTaken *const one = &s_taken[at];
        unsigned int seen = EMBED_CALL(wake_internal.wake_read, WakeCtx, .wake = &s_taken_wake);
        while ((EMBED_ATOMIC_LOAD(&one->reads) == TAKEN_READS) && (one->copies != EMBED_NULL))
        {
            if (stops)
            {
                EMBED_ATOMIC_STORE(&one->stops, 1u);
            }
            EMBED_CALL(wake_internal.wake_wait_seen, WakeCtx, .wake = &s_taken_wake, .seen = seen);
            seen = EMBED_CALL(wake_internal.wake_read, WakeCtx, .wake = &s_taken_wake);
        }
    }
}

void pages_copied_waited(void)
{
    taken_copies_settled(0);
}

void pages_copied_stopped(void)
{
    taken_copies_settled(1);
}

// the search of `key`, or EMBED_NULL
static PagesTaken *taken_search(const char *key)
{
    PagesTaken *found = EMBED_NULL;
    for (unsigned int at = 0u; (found == EMBED_NULL) && (at < TAKEN_GOING); at += 1u)
    {
        PagesTaken *const one = &s_taken[at];
        found = (one->taken && (one->match != EMBED_NULL) && taken_of(one, key)) ? one : EMBED_NULL;
    }
    return found;
}

int pages_sought_begin(const PagesSoughtCfg *args)
{
    pages_sought_left(args->key);
    if (args->lines == 0ULL)
    {
        return 0;
    }
    const PagesTakenCfg whole = {.key = args->key, .to = {args->lines - 1ULL, 0ULL}};
    return taken_begun(&whole, EMBED_NULL, args, EMBED_NULL) == PAGES_TAKEN_BEGUN;
}

int pages_sought_state(const char *key, int waits, PagesSought *sought)
{
    const PagesTaken *const one = taken_search(key);
    if (one == EMBED_NULL)
    {
        return 0;
    }
    if (waits)
    {
        job_workers_waited(&s_taken_worker, one->ticket);
    }
    // the state comes before the count, so that a search at its end has all its matches here
    sought->goes_on = EMBED_ATOMIC_LOAD(&one->reads) == TAKEN_READS;
    sought->stopped = !sought->goes_on && (EMBED_ATOMIC_LOAD(&one->stops) != 0u);
    sought->count = EMBED_ATOMIC_LOAD(&one->found);
    sought->match = one->match;
    return 1;
}

void pages_sought_left(const char *key)
{
    PagesTaken *const one = taken_search(key);
    if (one != EMBED_NULL)
    {
        EMBED_ATOMIC_STORE(&one->stops, 1u);
        taken_forgotten(one);
    }
}

int pages_sought_key(unsigned int at, char *key)
{
    const PagesTaken *const one = &s_taken[at];
    if (!one->taken || (one->match == EMBED_NULL))
    {
        return 0;
    }
    (void)cellul.copy(&(CatenaFinitaCfg){.dst = key, .src = one->key, .cap = NAME_MAX_LEN});
    return 1;
}

void pages_sought_stopped(const char *key)
{
    for (unsigned int at = 0u; at < TAKEN_GOING; at += 1u)
    {
        PagesTaken *const one = &s_taken[at];
        if ((EMBED_ATOMIC_LOAD(&one->reads) == TAKEN_READS) && (one->match != EMBED_NULL) && taken_of(one, key))
        {
            EMBED_ATOMIC_STORE(&one->stops, 1u);
        }
    }
}

int pages_read_begin(const PagesTakenCfg *args, PagesRead *read)
{
    if (taken_begun(args, EMBED_NULL, EMBED_NULL, &read->at) != PAGES_TAKEN_BEGUN)
    {
        return 0;
    }
    PagesTaken *const one = &s_taken[read->at];
    read->copy = &one->copy;
    read->stops = &one->stops;
    read->ends[0] = one->ends[0];
    read->ends[1] = one->ends[1];
    return 1;
}

int pages_read_same(const PagesRead *read)
{
    unsigned long long mark = 0ULL;
    return file_saving_mark(read->copy->path, &mark) && (mark == s_taken[read->at].mark);
}

void pages_read_ended(const PagesRead *read, int passed)
{
    PagesTaken *const one = &s_taken[read->at];
    if (passed)
    {
        EMBED_CALL(file_paging_copy_free, FilePagingCopyCfg, .copy = &one->copy);
    }
    taken_read(one, TAKEN_ENDED);
}

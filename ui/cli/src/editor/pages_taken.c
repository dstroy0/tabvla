// tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
// SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
// pages_taken.c: the worker that keeps the texts that edits take out of paged texts, and the places of its work
// (pages_taken.h)
#include "pages_taken.h"

#include "base/job_ring/job_workers.h"
#include "memoria_operor/memoria_operor.h"
#include "pages.h"
#include "platform/platform_pool.h"
#include "text/file_paging/file_saving.h"

// the texts on their way at once. The caller keeps one more itself
#define TAKEN_GOING_SHIFT 3u
#define TAKEN_GOING (1u << TAKEN_GOING_SHIFT)

// the bit of a stand-in, which no byte of a file has
#define TAKEN_STANDS_IN (1ULL << 63u)

// The states of a text at `reads`. READS is from the copy of the pieces, under the claim of the pages, to the last read
// of the worker. REFUSED is a text that the shadow did not take, with its pieces still there for one more try
#define TAKEN_ENDED 0u
#define TAKEN_READS 1u
#define TAKEN_REFUSED 2u

// A text on its way. The views alone read and write `taken`, `told` and the ticket. The rest is the worker's while
// `reads` is TAKEN_READS. `head` is the table as the worker gets it, with the first line and the last one alone
typedef struct
{
    int taken;
    int told;
    embed_atomic_u32 reads;
    embed_atomic_u32 stops;
    embed_u32 ticket;
    char key[NAME_MAX_LEN];
    unsigned long long stand_in;
    unsigned long long from;
    unsigned long long to;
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

PagesTakenAnswer pages_taken_begin(const PagesTakenCfg *args)
{
    if (job_workers_started(&s_taken_worker, 1u) == 0u)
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
    EMBED_ATOMIC_STORE(&one->stops, 0u);
    const PagesTakenAnswer answer = cli_pages_taken_begin(&(CliPagesTakenCfg){.key = one->key,
                                                                              .from = args->from,
                                                                              .to = args->to,
                                                                              .copy = &one->copy,
                                                                              .table = &one->head,
                                                                              .mark = &one->mark,
                                                                              .reads = &one->reads});
    if (answer != PAGES_TAKEN_BEGUN)
    {
        return answer;
    }
    // the first line and the last one are in the shadow, and the worker takes the lines between them
    one->from = args->from.line + 1ULL;
    one->to = args->to.line;
    s_stand_ins += 1ULL;
    one->stand_in = TAKEN_STANDS_IN | s_stand_ins;
    one->place.stand_in = one->stand_in;
    *args->stand_in = one->stand_in;
    one->taken = 1;
    one->ticket = job_workers_push(&s_taken_worker, one);
    return PAGES_TAKEN_BEGUN;
}

int pages_taken_stands_in(unsigned long long table)
{
    return (table & TAKEN_STANDS_IN) != 0ULL;
}

// the text forgotten after the wait for its worker, with the pieces that a refusal kept
static void taken_forgotten(PagesTaken *one)
{
    job_workers_waited(&s_taken_worker, one->ticket);
    if (EMBED_ATOMIC_LOAD(&one->reads) == TAKEN_REFUSED)
    {
        EMBED_CALL(file_paging_copy_free, FilePagingCopyCfg, .copy = &one->copy);
        EMBED_ATOMIC_STORE(&one->reads, TAKEN_ENDED);
    }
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
        if (one->taken && !one->told && (reads != TAKEN_READS))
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
        if (stops && (reads != TAKEN_ENDED) && taken_of(one, key))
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
            EMBED_ATOMIC_STORE(&one->stops, 1u);
            taken_forgotten(one);
        }
    }
}

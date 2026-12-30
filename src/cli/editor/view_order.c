// tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
// SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
// view_order.c: the parts of the lines, the workers that sort them, and the merge of the parts (view_order.h)
#include "view_order.h"

#include "base/job_ring/job_workers.h"
#include "base/pool/pool.h"
#include "memoria_operor/memoria_operor.h"
#include "pages.h"
#include "view_sort.h"

// The text and the lines of a part, past which it goes to a worker. A part has its text and its tables in memory, and
// the parts of the workers alone are there at one time
#define ORDER_TEXT (8ULL << 20u)
#define ORDER_LINES (1ULL << 20u)
// the bytes that go to the shadow in one job of the pages, and thus the longest that an edit waits for a part
#define ORDER_WRITE (1ULL << 20u)
// the bytes of a part that the merge has in memory, more where a line is longer
#define ORDER_WINDOW (256ULL << 10u)
// the bytes that the merge gives on at a time
#define ORDER_GIVEN (1ULL << 20u)

// Each line of a part in the shadow has a word before it. The low bits are its bytes, and the rest is its number in
// the text. A line of the pages has 48 MiB at most as the view shows it
#define ORDER_SIZE_BITS 26u
#define ORDER_SIZE_MASK ((1ULL << ORDER_SIZE_BITS) - 1ULL)
#define ORDER_WORD EMBED_SIZEOF(unsigned long long)

// the workers, which leave a core to the window, and the places of the parts that they have
#define ORDER_WORKERS 3u
#define ORDER_PLACES 4u
#define ORDER_PLACES_SHIFT 2u

// A part in the shadow. `at` has the byte of each write of ORDER_WRITE bytes, the last one shorter. `longest` is the
// most bytes that a line of it has with its word
typedef struct
{
    unsigned long long *at;
    unsigned long long size;
    unsigned long long longest;
} OrderPart;

// A part on its way to a worker, and its ticket where `taken` is 1. The lines have a line end after each. `done` is 1
// where the worker put the part into the shadow
typedef struct
{
    int taken;
    embed_u32 ticket;
    char *text;
    unsigned long long capacity;
    unsigned long long size;
    unsigned long long lines;
    unsigned long long first;
    OrderPart part;
    int done;
} OrderPlace;

// a part in the merge: the window of it at `cell`, with `used` bytes of which the line of now starts at `from`
typedef struct
{
    const OrderPart *part;
    char *cell;
    unsigned long long capacity;
    unsigned long long used;
    unsigned long long from;
    unsigned long long read;
    const char *line;
    unsigned long long size;
    unsigned long long number;
} OrderWindow;

// The order of now. The part `pushed` % ORDER_PLACES fills. The parts that ended are at `part`, in the order of their
// lines. The merge has the windows, and `winner` is a tree with a leaf for each. A node above two has the window whose
// line comes first. `repeat` has a bit for each line
typedef struct
{
    ViewOrderCfg cfg;
    int (*compare)(const CompareCfg *args);
    OrderPlace place[ORDER_PLACES];
    unsigned long long pushed;
    unsigned long long lines;
    OrderPart *part;
    unsigned int parts;
    unsigned int capacity;
    OrderWindow *window;
    unsigned int *winner;
    unsigned int leaves;
    unsigned char *repeat;
    int failed;
} Order;
static Order s_order;

// the number of a leaf that has no window, or whose window has no line more
#define ORDER_NONE (~0u)

static int order_stops(void)
{
    return EMBED_ATOMIC_LOAD(s_order.cfg.stops) != 0u;
}

// the sorted lines of a part put into the shadow through a cell of ORDER_WRITE bytes: 1, or 0 where a write failed
static int order_part_put(OrderPlace *place, const unsigned long long *start, const unsigned int *order)
{
    OrderPart *const part = &place->part;
    const unsigned long long most = place->size + (place->lines * ORDER_WORD);
    const unsigned long long writes = (most / ORDER_WRITE) + 1ULL;
    part->at = g_platform_guard->temporary_buf_alloc(writes * EMBED_SIZEOF(*part->at), g_views_owner);
    char *const cell = g_platform_guard->temporary_buf_alloc(ORDER_WRITE, g_views_owner);
    int put = (part->at != EMBED_NULL) && (cell != EMBED_NULL);
    unsigned long long used = 0ULL;
    for (unsigned long long at = 0ULL; put && (at < place->lines); at += 1ULL)
    {
        const unsigned int line = order[at];
        const unsigned long long length = start[line + 1u] - start[line] - 1ULL;
        const unsigned long long word = length | ((place->first + line) << ORDER_SIZE_BITS);
        part->longest = ((length + ORDER_WORD) > part->longest) ? (length + ORDER_WORD) : part->longest;
        // the word and then the bytes, each cut where the cell is full
        const char *const source[2] = {(const char *)&word, place->text + start[line]};
        const unsigned long long bytes[2] = {ORDER_WORD, length};
        for (unsigned int each = 0u; put && (each < 2u); each += 1u)
        {
            for (unsigned long long from = 0ULL; put && (from < bytes[each]);)
            {
                const unsigned long long room = ORDER_WRITE - used;
                const unsigned long long count = ((bytes[each] - from) < room) ? (bytes[each] - from) : room;
                memor.cpy(&(MemoriaCfg){.dst = cell + used, .src = source[each] + from, .bytes = count});
                used += count;
                from += count;
                if (used == ORDER_WRITE)
                {
                    put = !order_stops() &&
                          cli_pages_undo_put(&(CliPagesUndoCfg){.key = s_order.cfg.key,
                                                                .text = cell,
                                                                .size = used,
                                                                .at_out = &part->at[part->size / ORDER_WRITE]});
                    part->size += used;
                    used = 0ULL;
                }
            }
        }
    }
    if (put && (used != 0ULL))
    {
        put = cli_pages_undo_put(&(CliPagesUndoCfg){
            .key = s_order.cfg.key, .text = cell, .size = used, .at_out = &part->at[part->size / ORDER_WRITE]});
        part->size += used;
    }
    g_platform_guard->buf_release(cell, g_views_owner);
    return put;
}

// one part sorted by a worker. Where the pool closed first, the process ends, and the worker ends too
static int order_ran(void *job)
{
    // Explicit cast reads the job as the place that the caller pushed
    OrderPlace *const place = (OrderPlace *)job;
    PlatformPoolPass pass;
    if (!platform_pool_pass_entered(&pass))
    {
        return 0;
    }
    // Explicit cast takes the count, which ORDER_LINES and the lines of one block keep small
    const unsigned int count = (unsigned int)place->lines;
    const unsigned long long table =
        ((place->lines + 1ULL) * EMBED_SIZEOF(unsigned long long)) + (2ULL * place->lines * EMBED_SIZEOF(unsigned int));
    unsigned long long *const start =
        order_stops() ? EMBED_NULL : g_platform_guard->temporary_buf_alloc(table, g_views_owner);
    if (start != EMBED_NULL)
    {
        unsigned int *const order = (unsigned int *)(start + count + 1u);
        unsigned long long at = 0ULL;
        for (unsigned int line = 0u; line < count; line += 1u)
        {
            start[line] = at;
            order[line] = line;
            at = EMBED_CALL(text_at_size_classes.to_any, TextAtSizeClassesCfg, .text = place->text, .at = at,
                            .size = place->size, .set = "\n") +
                 1ULL;
        }
        start[count] = place->size;
        EMBED_CALL(view_lines_merge, ViewCtx, .text = place->text, .start = start, .order = order,
                   .work = order + count, .count_u32 = count, .compare = s_order.compare,
                   .descending = s_order.cfg.descending);
        place->done = order_part_put(place, start, order);
    }
    g_platform_guard->buf_release(start, g_views_owner);
    platform_pool_pass_left(&pass);
    return 1;
}

static EmbedTicketRingSlot s_order_jobs[ORDER_PLACES];
static JobWorkers s_order_worker = JOB_WORKERS_INIT(order_ran, s_order_jobs, ORDER_PLACES_SHIFT);

// the part of a place waited for, and kept with the parts before it
static void order_place_ended(OrderPlace *place)
{
    if (!place->taken)
    {
        return;
    }
    job_workers_waited(&s_order_worker, place->ticket);
    place->taken = 0;
    if (s_order.parts == s_order.capacity)
    {
        const unsigned int capacity = (s_order.capacity == 0u) ? 64u : (2u * s_order.capacity);
        OrderPart *const grown = g_platform_guard->temporary_buf_alloc(capacity * EMBED_SIZEOF(*grown), g_views_owner);
        if (grown == EMBED_NULL)
        {
            g_platform_guard->buf_release(place->part.at, g_views_owner);
            s_order.failed = 1;
            return;
        }
        if (s_order.part != EMBED_NULL)
        {
            memor.cpy(&(MemoriaCfg){.dst = grown, .src = s_order.part, .bytes = s_order.parts * EMBED_SIZEOF(*grown)});
        }
        g_platform_guard->buf_release(s_order.part, g_views_owner);
        s_order.part = grown;
        s_order.capacity = capacity;
    }
    s_order.failed = s_order.failed || !place->done;
    s_order.part[s_order.parts] = place->part;
    s_order.parts += 1u;
}

// The part that fills given to a worker. The next place is then the one that fills, after the part before in it ended.
// The parts end in the order of their lines, as each place waits in its turn
static void order_part_pushed(void)
{
    OrderPlace *const place = &s_order.place[s_order.pushed % ORDER_PLACES];
    if (place->lines != 0ULL)
    {
        place->ticket = job_workers_push(&s_order_worker, place);
        place->taken = 1;
        s_order.pushed += 1ULL;
    }
    OrderPlace *const next = &s_order.place[s_order.pushed % ORDER_PLACES];
    order_place_ended(next);
    next->size = 0ULL;
    next->lines = 0ULL;
    next->first = s_order.lines;
    next->part = (OrderPart){0};
    next->done = 0;
}

void view_order_begin(const ViewOrderCfg *args)
{
    memor.set(&(MemoriaCfg){.dst = &s_order, .val = 0, .bytes = EMBED_SIZEOF(s_order)});
    s_order.cfg = *args;
    s_order.compare = args->unique ? &view_lines_bytes : &view_lines_collated;
    s_order.failed = job_workers_started(&s_order_worker, ORDER_WORKERS) == 0u;
}

int view_order_put(const char *text, unsigned long long size, unsigned long long lines)
{
    OrderPlace *place = &s_order.place[s_order.pushed % ORDER_PLACES];
    const unsigned long long bytes = size + 1ULL;
    if (!s_order.failed && (place->lines != 0ULL) &&
        (((place->size + bytes) > ORDER_TEXT) || ((place->lines + lines) > ORDER_LINES)))
    {
        order_part_pushed();
        place = &s_order.place[s_order.pushed % ORDER_PLACES];
    }
    if (!s_order.failed && ((place->size + bytes) > place->capacity))
    {
        // the first block of a part alone comes here, as each part has room for ORDER_TEXT bytes
        g_platform_guard->buf_release(place->text, g_views_owner);
        place->capacity = (bytes > ORDER_TEXT) ? bytes : ORDER_TEXT;
        place->text = g_platform_guard->temporary_buf_alloc(place->capacity, g_views_owner);
        s_order.failed = place->text == EMBED_NULL;
        place->capacity = s_order.failed ? 0ULL : place->capacity;
    }
    if (s_order.failed || order_stops())
    {
        return 0;
    }
    memor.cpy(&(MemoriaCfg){.dst = place->text + place->size, .src = text, .bytes = size});
    place->size += size;
    place->lines += lines;
    s_order.lines += lines;
    const unsigned long long ends =
        EMBED_CALL(text_size_byte.count, TextSizeByteCfg, .text = text, .size = size, .byte = '\n');
    if (ends < lines)
    {
        // the last line of the text has no end of its own
        place->text[place->size] = '\n';
        place->size += 1ULL;
    }
    return 1;
}

// `size` bytes of a part from its byte `from`, read out of the shadow into `into`
static int order_part_read(const OrderPart *part, unsigned long long from, char *into, unsigned long long size)
{
    int read = 1;
    for (unsigned long long at = 0ULL; read && (at < size);)
    {
        const unsigned long long inside = (from + at) % ORDER_WRITE;
        const unsigned long long room = ORDER_WRITE - inside;
        const unsigned long long count = ((size - at) < room) ? (size - at) : room;
        unsigned long long got = 0ULL;
        // Explicit cast reads the chars of the window as bytes
        read = EMBED_CALL(path_from_internal.file_read_at, PathFromCtx, .path = s_order.cfg.shadow,
                          .from = part->at[(from + at) / ORDER_WRITE] + inside,
                          .bytes_bytes = (unsigned char *)into + at, .count_u64 = count, .got = &got) &&
               (got == count);
        at += count;
    }
    return read;
}

// The next line of a window, with more of its part read where the window has no whole line. `line` is EMBED_NULL past
// the last. 1, or 0 where a read failed or the order stopped
static int order_window_next(OrderWindow *window)
{
    window->from += (window->line != EMBED_NULL) ? (window->size + ORDER_WORD) : 0ULL;
    window->line = EMBED_NULL;
    unsigned long long left = window->used - window->from;
    unsigned long long word = 0ULL;
    if (left >= ORDER_WORD)
    {
        memor.cpy(&(MemoriaCfg){.dst = &word, .src = window->cell + window->from, .bytes = ORDER_WORD});
    }
    if (((left < ORDER_WORD) || ((left - ORDER_WORD) < (word & ORDER_SIZE_MASK))) &&
        (window->read < window->part->size))
    {
        memor.move_down(&(MemoriaCfg){.dst = window->cell, .src = window->cell + window->from, .bytes = left});
        const unsigned long long rest = window->part->size - window->read;
        const unsigned long long room = window->capacity - left;
        const unsigned long long count = (rest < room) ? rest : room;
        if (order_stops() || !order_part_read(window->part, window->read, window->cell + left, count))
        {
            return 0;
        }
        window->read += count;
        window->from = 0ULL;
        window->used = left + count;
        left = window->used;
        memor.cpy(&(MemoriaCfg){.dst = &word, .src = window->cell, .bytes = ORDER_WORD});
    }
    if (left != 0ULL)
    {
        window->line = window->cell + window->from + ORDER_WORD;
        window->size = word & ORDER_SIZE_MASK;
        window->number = word >> ORDER_SIZE_BITS;
    }
    return 1;
}

// The window of two whose line comes first, or ORDER_NONE where neither has one. Of two level lines, the one of the
// part before comes first
static unsigned int order_first(unsigned int one, unsigned int other)
{
    const OrderWindow *const left = (one != ORDER_NONE) ? &s_order.window[one] : EMBED_NULL;
    const OrderWindow *const right = (other != ORDER_NONE) ? &s_order.window[other] : EMBED_NULL;
    if ((right == EMBED_NULL) || (right->line == EMBED_NULL))
    {
        return ((left != EMBED_NULL) && (left->line != EMBED_NULL)) ? one : ORDER_NONE;
    }
    if ((left == EMBED_NULL) || (left->line == EMBED_NULL))
    {
        return other;
    }
    const int compared = EMBED_CALL(s_order.compare, CompareCfg, .one = left->line, .one_length = left->size,
                                    .other = right->line, .other_length = right->size);
    return ((s_order.cfg.descending ? -compared : compared) <= 0) ? one : other;
}

// Every part waited for, and a window made on each with its first line. 1, or 0 where a part or a cell failed
static int order_merge_begun(void)
{
    order_part_pushed();
    for (unsigned long long next = 0ULL; next < ORDER_PLACES; next += 1ULL)
    {
        OrderPlace *const place = &s_order.place[(s_order.pushed + next) % ORDER_PLACES];
        order_place_ended(place);
        // the merge needs the memory of the parts
        g_platform_guard->buf_release(place->text, g_views_owner);
        place->text = EMBED_NULL;
        place->capacity = 0ULL;
    }
    if (s_order.failed || (s_order.parts == 0u))
    {
        return 0;
    }
    s_order.leaves = 1u;
    while (s_order.leaves < s_order.parts)
    {
        s_order.leaves *= 2u;
    }
    const unsigned long long windows = s_order.parts * EMBED_SIZEOF(*s_order.window);
    s_order.window = g_platform_guard->temporary_buf_alloc(windows, g_views_owner);
    s_order.winner =
        g_platform_guard->temporary_buf_alloc(2ULL * s_order.leaves * EMBED_SIZEOF(*s_order.winner), g_views_owner);
    if (s_order.window == EMBED_NULL)
    {
        return 0;
    }
    memor.set(&(MemoriaCfg){.dst = s_order.window, .val = 0, .bytes = windows});
    int begun = s_order.winner != EMBED_NULL;
    for (unsigned int at = 0u; begun && (at < s_order.parts); at += 1u)
    {
        OrderWindow *const window = &s_order.window[at];
        window->part = &s_order.part[at];
        window->capacity = (window->part->longest > ORDER_WINDOW) ? window->part->longest : ORDER_WINDOW;
        window->cell = g_platform_guard->temporary_buf_alloc(window->capacity, g_views_owner);
        begun = (window->cell != EMBED_NULL) && order_window_next(window);
    }
    for (unsigned int at = 0u; begun && (at < s_order.leaves); at += 1u)
    {
        s_order.winner[s_order.leaves + at] = (at < s_order.parts) ? at : ORDER_NONE;
    }
    for (unsigned int node = s_order.leaves - 1u; begun && (node != 0u); node -= 1u)
    {
        s_order.winner[node] = order_first(s_order.winner[2u * node], s_order.winner[(2u * node) + 1u]);
    }
    return begun;
}

// the window whose line comes next, or EMBED_NULL past the last line
static OrderWindow *order_merge_line(void)
{
    // a tree of one leaf has its window at the root, and that is the leaf
    const unsigned int first = s_order.winner[1];
    return ((first != ORDER_NONE) && (s_order.window[first].line != EMBED_NULL)) ? &s_order.window[first] : EMBED_NULL;
}

// the first line taken out of the merge, and the nodes over its leaf made again: 1, or 0 where a read failed
static int order_merge_next(void)
{
    const unsigned int first = s_order.winner[1];
    if (!order_window_next(&s_order.window[first]))
    {
        return 0;
    }
    for (unsigned int node = (s_order.leaves + first) / 2u; node != 0u; node /= 2u)
    {
        s_order.winner[node] = order_first(s_order.winner[2u * node], s_order.winner[(2u * node) + 1u]);
    }
    return 1;
}

int view_order_sorted(const ClipboardEachCtx *out, int *moved)
{
    if (!order_merge_begun())
    {
        return 0;
    }
    char *const cell = g_platform_guard->temporary_buf_alloc(ORDER_GIVEN, g_views_owner);
    int given = cell != EMBED_NULL;
    unsigned long long used = 0ULL;
    unsigned long long count = 0ULL;
    for (const OrderWindow *line = given ? order_merge_line() : EMBED_NULL; given && (line != EMBED_NULL);
         line = given ? order_merge_line() : EMBED_NULL)
    {
        *moved = *moved || (line->number != count);
        const unsigned long long ends = (count != 0ULL) ? 1ULL : 0ULL;
        if ((used + ends + line->size) > ORDER_GIVEN)
        {
            given =
                (used == 0ULL) || out->each(&(ClipboardPiece){.bytes = cell, .size = used, .context = out->context});
            used = 0ULL;
        }
        if (ends != 0ULL)
        {
            cell[used] = '\n';
            used += 1ULL;
        }
        if (given && ((used + line->size) > ORDER_GIVEN))
        {
            // a line longer than the cell goes on its own, after the end of the line before it
            given = ((used == 0ULL) ||
                     out->each(&(ClipboardPiece){.bytes = cell, .size = used, .context = out->context})) &&
                    out->each(&(ClipboardPiece){.bytes = line->line, .size = line->size, .context = out->context});
            used = 0ULL;
        }
        else if (given)
        {
            memor.cpy(&(MemoriaCfg){.dst = cell + used, .src = line->line, .bytes = line->size});
            used += line->size;
        }
        count += 1ULL;
        given = given && order_merge_next();
    }
    given = given && (count == s_order.lines) &&
            ((used == 0ULL) || out->each(&(ClipboardPiece){.bytes = cell, .size = used, .context = out->context}));
    g_platform_guard->buf_release(cell, g_views_owner);
    return given;
}

int view_order_repeats(int *moved)
{
    if (!order_merge_begun())
    {
        return 0;
    }
    unsigned long long longest = 0ULL;
    for (unsigned int at = 0u; at < s_order.parts; at += 1u)
    {
        longest = (s_order.part[at].longest > longest) ? s_order.part[at].longest : longest;
    }
    const unsigned long long bits = (s_order.lines / 8ULL) + 1ULL;
    s_order.repeat = g_platform_guard->temporary_buf_alloc(bits, g_views_owner);
    // the line before, as its window can read on
    char *const before = g_platform_guard->temporary_buf_alloc(longest, g_views_owner);
    int read = (s_order.repeat != EMBED_NULL) && (before != EMBED_NULL);
    if (read)
    {
        memor.set(&(MemoriaCfg){.dst = s_order.repeat, .val = 0, .bytes = bits});
    }
    unsigned long long size = 0ULL;
    unsigned long long count = 0ULL;
    for (const OrderWindow *line = read ? order_merge_line() : EMBED_NULL; read && (line != EMBED_NULL);
         line = read ? order_merge_line() : EMBED_NULL)
    {
        if ((count != 0ULL) && (size == line->size) &&
            (memor.cmp(&(MemoriaCfg){.src = before, .other = line->line, .bytes = size}) == 0))
        {
            // Explicit cast keeps the byte, whose bits stay inside it
            s_order.repeat[line->number / 8ULL] =
                (unsigned char)(s_order.repeat[line->number / 8ULL] | (1u << (line->number % 8ULL)));
            *moved = 1;
        }
        else
        {
            size = line->size;
            memor.cpy(&(MemoriaCfg){.dst = before, .src = line->line, .bytes = size});
        }
        count += 1ULL;
        read = order_merge_next();
    }
    g_platform_guard->buf_release(before, g_views_owner);
    return read && (count == s_order.lines);
}

int view_order_repeated(unsigned long long line)
{
    return ((s_order.repeat[line / 8ULL] >> (line % 8ULL)) & 1u) != 0u;
}

void view_order_end(void)
{
    for (unsigned int at = 0u; at < ORDER_PLACES; at += 1u)
    {
        OrderPlace *const place = &s_order.place[at];
        if (place->taken)
        {
            job_workers_waited(&s_order_worker, place->ticket);
            g_platform_guard->buf_release(place->part.at, g_views_owner);
            place->taken = 0;
        }
        g_platform_guard->buf_release(place->text, g_views_owner);
    }
    for (unsigned int at = 0u; at < s_order.parts; at += 1u)
    {
        g_platform_guard->buf_release(s_order.part[at].at, g_views_owner);
        if (s_order.window != EMBED_NULL)
        {
            g_platform_guard->buf_release(s_order.window[at].cell, g_views_owner);
        }
    }
    g_platform_guard->buf_release(s_order.part, g_views_owner);
    g_platform_guard->buf_release(s_order.window, g_views_owner);
    g_platform_guard->buf_release(s_order.winner, g_views_owner);
    g_platform_guard->buf_release(s_order.repeat, g_views_owner);
    memor.set(&(MemoriaCfg){.dst = &s_order, .val = 0, .bytes = EMBED_SIZEOF(s_order)});
}

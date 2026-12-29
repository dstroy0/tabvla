// tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
// SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
// view_change.c: the lines of a change of many lines. The worker of the paste reads them from a copy of the pieces, a
// block at a time (view_change.h)
#include "view_change.h"

#include "base/pool/pool.h"
#include "memoria_operor/memoria_operor.h"
#include "pages_taken.h"
#include "text/file_paging/file_paging.h"
#include "text/json_tree/json_tree.h"
#include "text/text.h"
#include "view_cursors.h"
#include "view_lines.h"
#include "view_order.h"
#include "view_paste.h"
#include "view_units.h"

// The change that goes on, one at a time as the paste is. `view` is the record as the change began, for its cursor and
// its language. The rest up to `read` is the change of the caller. Then come the marks of a comment, and what the
// worker saw of the lines so far. `ordered` is the KiB that went to an order
typedef struct
{
    CliView view;
    ViewChangeType type;
    unsigned int mode;
    int deeper;
    int descending;
    unsigned long long first;
    unsigned long long last;
    unsigned long long width;
    PagesRead read;
    unsigned long long token;
    unsigned long long token_units;
    unsigned long long lead;
    int any;
    int marked;
    int in_word;
    int changed;
    unsigned long long seen;
    Position cursor;
    Position anchor;
    embed_atomic_u32 ordered;
} ViewChange;
static ViewChange s_change;

// a block of the lines, its first line and how many, with a line end after each but the last of the span
typedef struct
{
    const char *text;
    unsigned long long size;
    unsigned long long line;
    unsigned long long lines;
} ChangeBlock;

// The lines of the span in blocks, each given to `each`. A byte that starts no whole character goes as U+FFFD, as the
// view shows it. 1, or 0 where a read failed, the change stopped, or `each` gave 0
static int change_blocks(int (*each)(const ChangeBlock *block, const ClipboardEachCtx *out),
                         const ClipboardEachCtx *out)
{
    FilePageLines lines = {.owner = g_views_owner};
    unsigned long long block_max = FILE_PAGE_BLOCK;
    unsigned long long longer = 0ULL;
    unsigned long long line = s_change.first;
    const unsigned long long total = s_change.last + 1ULL;
    int read = 1;
    while (read && (line < total))
    {
        unsigned long long next = line;
        read = (EMBED_ATOMIC_LOAD(s_change.read.stops) == 0u) &&
               (EMBED_CALL(file_paging_block_read, FilePagingBlockCfg, .paged = s_change.read.copy, .from = line,
                           .total = total, .block_max = &block_max, .to = &next, .line = &longer,
                           .lines = &lines) == FILE_PAGE_DONE) &&
               (lines.count != 0ULL);
        // each byte takes three at most
        const unsigned long long capacity = read ? ((3ULL * lines.used) + lines.count + 1ULL) : 1ULL;
        char *const cell = read ? g_platform_guard->temporary_buf_alloc(capacity, g_views_owner) : EMBED_NULL;
        VerbaLinea joined = {cell, capacity, 0ULL};
        for (unsigned long long at = 0ULL; (cell != EMBED_NULL) && (at < lines.count); at += 1ULL)
        {
            const int last = (line + at) == s_change.last;
            const unsigned long long length = lines.length[at];
            const unsigned long long start = ((line + at) == s_change.first) ? s_change.read.ends[0] : 0ULL;
            const unsigned long long end = (last && (s_change.read.ends[1] < length)) ? s_change.read.ends[1] : length;
            // Explicit cast reads the chars of the line as bytes
            EMBED_CALL(json_tree_length_out.lossy, JsonTreeLengthOutCfg, .out = &joined,
                       .text_bytes = (const unsigned char *)lines.text + lines.start[at] + start,
                       .length = (end > start) ? (end - start) : 0ULL);
            mmgr_line_put(&joined, last ? "" : "\n");
        }
        const ChangeBlock block = {cell, joined.at, line, lines.count};
        read = (cell != EMBED_NULL) && mmgr_line_ok(&joined) && each(&block, out);
        g_platform_guard->buf_release(cell, g_views_owner);
        line += read ? lines.count : 0ULL;
    }
    EMBED_CALL(file_paging_lines_free, FilePagingLinesCfg, .lines = &lines);
    return read;
}

// the filled lines of a block seen for a comment: whether each has the mark past its blanks, and the least of the
// blanks
static int change_comment_seen(const ChangeBlock *block, const ClipboardEachCtx *out)
{
    (void)out;
    unsigned long long from = 0ULL;
    for (unsigned long long at = 0ULL; at < block->lines; at += 1ULL)
    {
        const unsigned long long end =
            EMBED_CALL(view_line_end, ViewCtx, .text = block->text, .size = block->size, .from_u64 = from);
        const unsigned long long blanks =
            EMBED_CALL(view_line_blanks, ViewCtx, .text = block->text, .from_u64 = from, .to_u64 = end);
        if (blanks < end)
        {
            s_change.any = 1;
            s_change.lead = ((blanks - from) < s_change.lead) ? (blanks - from) : s_change.lead;
            s_change.marked =
                s_change.marked && ((end - blanks) >= s_change.token) &&
                (memor.cmp(&(MemoriaCfg){
                     .src = block->text + blanks, .other = s_change.view.comment_line, .bytes = s_change.token}) == 0);
        }
        from = end + 1ULL;
    }
    return 1;
}

// The bytes of ASCII of `text` from `at` on, in capitals where `upper` and else in small characters, put at `put`. The
// return is the first byte past them. Most text is ASCII, and no other step of a change of case has as many bytes
static unsigned long long change_ascii_put(const ChangeBlock *block, unsigned long long at, char *put, int upper)
{
    const unsigned char first = upper ? (unsigned char)'a' : (unsigned char)'A';
    // Explicit casts read the chars as bytes
    const unsigned char *const text = (const unsigned char *)block->text;
    unsigned char *const cased = (unsigned char *)put;
    while ((at < block->size) && (text[at] < 0x80u))
    {
        const unsigned char other = (unsigned char)(((unsigned char)(text[at] - first) < 26u) ? 0x20u : 0u);
        // the two cases of a letter differ in one bit
        cased[at] = (unsigned char)(text[at] ^ other);
        at += 1ULL;
    }
    return at;
}

// the characters of a block in the case of the change, into `put`. The return is their bytes
static unsigned long long change_case_put(const ChangeBlock *block, char *put, unsigned long long capacity)
{
    VerbaLinea cased = {put, capacity, 0ULL};
    for (unsigned long long at = 0ULL; at < block->size;)
    {
        if (s_change.mode != 2u)
        {
            // a character keeps its bytes in either case, and the two texts are thus at one place
            at = change_ascii_put(block, at, put, s_change.mode == 1u);
            cased.at = at;
            if (at == block->size)
            {
                break;
            }
        }
        unsigned long long bytes = 0ULL;
        const unsigned int unit = EMBED_CALL(platform_text_at.character, TextAtCfg, .text = block->text,
                                             .size = block->size, .at = at, .length = &bytes);
        at += bytes;
        const int titles = s_change.mode == 2u;
        const int begins = titles && !s_change.in_word && EMBED_CALL(view_unit_character, ViewCtx, .unit = unit);
        s_change.in_word =
            titles && (begins || (s_change.in_word && EMBED_CALL(view_unit_word_on, ViewCtx, .unit = unit)));
        // a character of a title outside a word stays as it is
        const int stays = titles && !s_change.in_word;
        EMBED_CALL(line_character_internal.utf8_append, LineLetterCtx, .line = &cased,
                   .character = stays ? unit
                                      : EMBED_CALL(view_unit_case, ViewCtx, .unit = unit,
                                                   .upper = begins || (s_change.mode == 1u)));
    }
    return cased.at;
}

// the lines of a block with their indentation or their marks changed, into `put`. The return is their bytes
static unsigned long long change_lines_put(const ChangeBlock *block, char *put)
{
    const CliView *const view = &s_change.view;
    const int selected = EMBED_CALL(view_select, ViewCtx, .view_read = view);
    const int after = selected && EMBED_CALL(view_before, ViewCtx, .one = view->cursor, .other = view->anchor);
    const int tabs = view->indent.tabs == 1;
    unsigned long long from = 0ULL;
    unsigned long long at = 0ULL;
    for (unsigned long long each = 0ULL; each < block->lines; each += 1ULL)
    {
        const unsigned long long line = block->line + each;
        const unsigned long long end =
            EMBED_CALL(view_line_end, ViewCtx, .text = block->text, .size = block->size, .from_u64 = from);
        const unsigned long long blanks =
            EMBED_CALL(view_line_blanks, ViewCtx, .text = block->text, .from_u64 = from, .to_u64 = end);
        if (s_change.type == VIEW_CHANGE_INDENT)
        {
            const unsigned long long step = tabs ? 1ULL : s_change.width;
            const int filled = (blanks < end) || (s_change.first == s_change.last);
            at = EMBED_CALL(view_indent_line, ViewCtx, .view_read = view, .text = block->text, .from_u64 = from,
                            .to_u64 = end, .line = line, .mark = put, .at = at, .deeper = s_change.deeper,
                            .count = filled ? step : 0ULL, .width = s_change.width, .tabs = tabs, .selected = selected,
                            .cursor_pointer = &s_change.cursor, .anchor_pointer = &s_change.anchor);
        }
        else if (blanks < end)
        {
            at = EMBED_CALL(view_comment_line, ViewCtx, .view_read = view, .text = block->text, .from_u64 = from,
                            .to_u64 = end, .start_value = blanks, .line = line, .mark = put, .at = at,
                            .marked = s_change.marked, .col = s_change.lead, .count = s_change.token,
                            .units_u64 = s_change.token_units, .after = after, .cursor_pointer = &s_change.cursor,
                            .anchor_pointer = &s_change.anchor);
        }
        else
        {
            memor.cpy(&(MemoriaCfg){.dst = put + at, .src = block->text + from, .bytes = end - from});
            at += end - from;
        }
        if (end < block->size)
        {
            put[at] = '\n';
            at += 1ULL;
        }
        from = end + 1ULL;
    }
    return at;
}

// a block of the lines changed, and given to the paste
static int change_block_put(const ChangeBlock *block, const ClipboardEachCtx *out)
{
    const unsigned long long more = (s_change.type == VIEW_CHANGE_INDENT)    ? (s_change.width + 1ULL)
                                    : (s_change.type == VIEW_CHANGE_COMMENT) ? (s_change.token + 1ULL)
                                                                             : 0ULL;
    const unsigned long long capacity = block->size + (block->lines * more) + 1ULL;
    char *const put = g_platform_guard->temporary_buf_alloc(capacity, g_views_owner);
    if (put == EMBED_NULL)
    {
        return 0;
    }
    const unsigned long long size =
        (s_change.type == VIEW_CHANGE_CASE) ? change_case_put(block, put, capacity) : change_lines_put(block, put);
    s_change.changed = s_change.changed || (size != block->size) ||
                       (memor.cmp(&(MemoriaCfg){.src = put, .other = block->text, .bytes = size}) != 0);
    const int given =
        (size == 0ULL) || out->each(&(ClipboardPiece){.bytes = put, .size = size, .context = out->context});
    g_platform_guard->buf_release(put, g_views_owner);
    return given;
}

// a block of the lines given to the order
static int change_order_put(const ChangeBlock *block, const ClipboardEachCtx *out)
{
    (void)out;
    s_change.seen += block->size;
    // Explicit cast takes the count, which a word has room for
    EMBED_ATOMIC_STORE(&s_change.ordered, (embed_u32)(s_change.seen >> 10u));
    return view_order_put(block->text, block->size, block->lines);
}

// the lines of a block that repeat no line before them, given to the paste
static int change_unique_put(const ChangeBlock *block, const ClipboardEachCtx *out)
{
    char *const put = g_platform_guard->temporary_buf_alloc(block->size + 2ULL, g_views_owner);
    if (put == EMBED_NULL)
    {
        return 0;
    }
    unsigned long long from = 0ULL;
    unsigned long long at = 0ULL;
    for (unsigned long long each = 0ULL; each < block->lines; each += 1ULL)
    {
        const unsigned long long line = (block->line - s_change.first) + each;
        const unsigned long long end =
            EMBED_CALL(view_line_end, ViewCtx, .text = block->text, .size = block->size, .from_u64 = from);
        if (!view_order_repeated(line))
        {
            // the first line repeats none, and each line that stays after it begins past a line end
            if (line != 0ULL)
            {
                put[at] = '\n';
                at += 1ULL;
            }
            memor.cpy(&(MemoriaCfg){.dst = put + at, .src = block->text + from, .bytes = end - from});
            at += end - from;
        }
        from = end + 1ULL;
    }
    const int given = (at == 0ULL) || out->each(&(ClipboardPiece){.bytes = put, .size = at, .context = out->context});
    g_platform_guard->buf_release(put, g_views_owner);
    return given;
}

// the lines sorted, or without those that repeat one before them, read as the text of a paste
static int change_order_read(const ClipboardEachCtx *args)
{
    const int unique = s_change.type == VIEW_CHANGE_UNIQUE;
    int moved = 0;
    view_order_begin(&(ViewOrderCfg){.key = s_change.view.key,
                                     .shadow = s_change.read.copy->shadow,
                                     .stops = s_change.read.stops,
                                     .descending = s_change.descending,
                                     .unique = unique});
    int whole = change_blocks(change_order_put, args);
    if (whole && unique)
    {
        whole = view_order_repeats(&moved) && (!moved || change_blocks(change_unique_put, args));
    }
    else if (whole)
    {
        whole = view_order_sorted(args, &moved);
    }
    view_order_end();
    s_change.changed = !whole || moved;
    return whole;
}

// The changed lines, read as the text of a paste. 1, or 0 where the change stopped or left the lines as they were
static int change_read(const ClipboardEachCtx *args)
{
    if (view_change_orders())
    {
        return change_order_read(args) && s_change.changed && pages_read_same(&s_change.read);
    }
    if ((s_change.type == VIEW_CHANGE_COMMENT) && (!change_blocks(change_comment_seen, args) || !s_change.any))
    {
        // lines of blanks alone take no mark
        return 0;
    }
    // a file that changed as the worker read it has other lines
    return change_blocks(change_block_put, args) && s_change.changed && pages_read_same(&s_change.read);
}

static void change_ended(int passed)
{
    pages_read_ended(&s_change.read, passed);
}

ViewChangeAnswer view_change_begin(const ViewChangeCfg *args)
{
    PagesRead read;
    if (!pages_read_begin(&(PagesTakenCfg){.key = args->view->key, .from = args->from, .to = args->to}, &read))
    {
        return VIEW_CHANGE_SHORT;
    }
    if (view_paste_state() != VIEW_PASTE_NONE)
    {
        // the record of the change before this one is the worker's still
        pages_read_ended(&read, 1);
        return VIEW_CHANGE_BUSY;
    }
    memor.cpy(&(MemoriaCfg){.dst = &s_change.view, .src = args->view, .bytes = EMBED_SIZEOF(s_change.view)});
    const CliView *const view = &s_change.view;
    s_change.type = args->type;
    s_change.mode = args->mode;
    s_change.deeper = args->deeper;
    s_change.descending = args->descending;
    s_change.seen = 0ULL;
    EMBED_ATOMIC_STORE(&s_change.ordered, 0u);
    s_change.first = args->from.line;
    s_change.last = args->to.line;
    s_change.width = EMBED_CALL(view_tab, ViewCtx, .view_read = view);
    s_change.read = read;
    s_change.token = cellul.len(&(CatenaFinitaCfg){.src = view->comment_line, .cap = EMBED_SIZEOF(view->comment_line)});
    s_change.token_units =
        EMBED_CALL(text_size_byte.units, TextSizeByteCfg, .text = view->comment_line, .size = s_change.token);
    s_change.lead = ~0ULL;
    s_change.any = 0;
    s_change.marked = 1;
    s_change.in_word = 0;
    s_change.changed = 0;
    s_change.cursor = view->cursor;
    s_change.anchor = view->anchor;
    const ViewPasteState state = view_paste_begin(
        &(ViewPasteCfg){.key = args->view->key, .read = change_read, .ended = change_ended, .direct = 1});
    if (state == VIEW_PASTE_NONE)
    {
        pages_read_ended(&read, 1);
        return VIEW_CHANGE_BUSY;
    }
    return VIEW_CHANGE_BEGUN;
}

int view_change_same(void)
{
    return !s_change.changed;
}

int view_change_orders(void)
{
    return (s_change.type == VIEW_CHANGE_SORT) || (s_change.type == VIEW_CHANGE_UNIQUE);
}

unsigned long long view_change_bytes(unsigned long long written)
{
    // an order reads each line before it writes one, and each of the two is half of its way
    const unsigned long long ordered = (unsigned long long)EMBED_ATOMIC_LOAD(&s_change.ordered) << 10u;
    return view_change_orders() ? ((ordered + written) / 2ULL) : written;
}

void view_change_places(Position *cursor, Position *anchor)
{
    *cursor = s_change.cursor;
    *anchor = s_change.anchor;
}

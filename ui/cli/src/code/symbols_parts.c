// tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
// SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
// symbols_parts.c: the calls of symbols_parts.h. The leaves of a batch of whole lines go after those that the last part
// left. The scan then finds the last place where a part can end, and the reader gets the leaves before it
#include "symbols_parts.h"
#include "../editor/pages.h"
#include "../editor/pages_follow.h"
#include "base/pool/pool.h"
#include "base/system_calls/command_line_base.h"
#include "embed_dispatch_layout.h"
#include "embed_atomic.h"
#include "platform/platform.h"
#include "symbols_effect_walk.h"
#include "symbols_stored.h"
#include "text/text.h"

// the bytes that the parts colored
static embed_atomic_u64 s_parts_bytes;

unsigned long long cli_leaf_parts_bytes(void)
{
    return EMBED_ATOMIC_LOAD(&s_parts_bytes);
}

int cli_leaf_parts_wanted(const char *full, unsigned long long source_size)
{
    unsigned long long size = source_size;
    if (source_size == 0ULL)
    {
        (void)platform_file_size(full, &size);
    }
    return (size > CLI_SYMBOLS_LARGEST) || ((source_size == 0ULL) && cli_pages_opened(full));
}

// Whether an open text has the file of the parts with edits. A text with none has the lines of its file. A text that
// opened just now has no index of its lines yet, and the call waits for it
static int cli_parts_text_edited(CliLeafParts *parts)
{
    CliPagesFollowRead first = {
        .from = 0ULL, .to = 1ULL, .text = parts->text, .capacity = CLI_PARTS_BATCH, .enough = CLI_PARTS_BATCH};
    int edited = cli_pages_opened(parts->full) && cli_pages_open_read(parts->full, &first);
    if (!edited && (first.key[0] != '\0'))
    {
        unsigned long long lines = 0ULL;
        (void)EMBED_CALL(cli_pages_whole, CliPagesCfg, .key = first.key, .lines = &lines);
        edited = cli_pages_open_read(parts->full, &first);
    }
    return edited;
}

int cli_leaf_parts_begin(CliLeafParts *parts, const char *path, const char *full, const char *source,
                         unsigned long long source_size)
{
    memor.set(&(MemoriaCfg){.dst = parts, .val = 0, .bytes = EMBED_SIZEOF(*parts)});
    parts->path = path;
    parts->source = source;
    parts->source_size = source_size;
    (void)cellul.copy(&(CatenaFinitaCfg){.dst = parts->full, .src = full, .cap = PATH_MAX_LEN});
    (void)cellul.copy(&(CatenaFinitaCfg){.dst = parts->state, .src = "root", .cap = CLI_SYMBOLS_STATE});
    parts->capacity = 2ULL * CLI_PARTS_BATCH;
    parts->text = g_platform_guard->temporary_buf_alloc(parts->capacity + FILE_SLACK, g_code_owner);
    parts->refused = parts->text == EMBED_NULL;
    if (source == EMBED_NULL)
    {
        // the walk that goes on colors this very file, and its leaves come from there
        cli_long_waited(path);
    }
    parts->opened = !parts->refused && (source == EMBED_NULL) && cli_parts_text_edited(parts);
    return !parts->refused;
}

void cli_leaf_parts_end(CliLeafParts *parts)
{
    g_platform_guard->buf_release(parts->text, g_code_owner);
    g_platform_guard->buf_release(parts->read.leaf, g_leaves_owner);
    parts->text = EMBED_NULL;
    parts->read.leaf = EMBED_NULL;
}

// The cell of the text two times as large, with its text in it. 1, or 0 where it is at its max or the cells refuse it
static int cli_parts_text_grown(CliLeafParts *parts)
{
    const unsigned long long capacity = parts->capacity * 2ULL;
    char *const grown = (capacity <= CLI_PARTS_TEXT)
                            ? g_platform_guard->temporary_buf_alloc(capacity + FILE_SLACK, g_code_owner)
                            : EMBED_NULL;
    if (grown == EMBED_NULL)
    {
        return 0;
    }
    memor.cpy(&(MemoriaCfg){.dst = grown, .src = parts->text, .bytes = (embed_word)parts->size});
    g_platform_guard->buf_release(parts->text, g_code_owner);
    parts->text = grown;
    parts->capacity = capacity;
    return 1;
}

// The lines of the open text after those read, `room` bytes of them at most, into the cell after the text there. One
// read of the pages gives some lines, and the call reads on until the room is full. A line that does not fit comes with
// the next room. 1, or 0 where the text did not read
static int cli_parts_lines_read(const CliLeafParts *parts, unsigned long long room, unsigned long long *got, int *ended)
{
    unsigned long long from = parts->read.lines;
    int more = 1;
    *got = 0ULL;
    *ended = 0;
    while (more)
    {
        CliPagesFollowRead lines = {.from = from,
                                    .to = 0xffffffffULL,
                                    .text = parts->text + parts->size + *got,
                                    .capacity = room - *got,
                                    .enough = room - *got};
        if (!cli_pages_open_read(parts->full, &lines))
        {
            return 0;
        }
        *got += lines.size;
        *ended = lines.ended && !lines.longer;
        from += lines.lines;
        more = !lines.ended && !lines.longer && (*got < room);
    }
    return 1;
}

// `room` bytes at most of the text after those read, into the cell after the text there, and how many into `got`. The
// lines of an open text come whole, and the others end where the room does. 1, or 0 where the text did not read
static int cli_parts_bytes_read(CliLeafParts *parts, unsigned long long room, unsigned long long *got)
{
    char *const there = parts->text + parts->size;
    *got = 0ULL;
    if (parts->source != EMBED_NULL)
    {
        const unsigned long long rest = parts->source_size - parts->from;
        *got = (rest < room) ? rest : room;
        memor.cpy(&(MemoriaCfg){.dst = there, .src = parts->source + parts->from, .bytes = (embed_word)*got});
        parts->ended = *got == rest;
        return 1;
    }
    if (!parts->opened)
    {
        const int read =
            EMBED_CALL(path_from_internal.file_read_at, PathFromCtx, .path = parts->full, .from = parts->from,
                       .bytes_bytes = (unsigned char *)there, .count_u64 = room, .got = got);
        parts->ended = *got < room;
        return read;
    }
    return cli_parts_lines_read(parts, room, got, &parts->ended);
}

// A batch of whole lines read into the cell after the text there, its bytes into `added`. The batch and the cell grow
// for a line longer than a batch. A batch that starts at a part of the walk ends with it, as the next part can have its
// leaves. 1, or 0 where the text did not read or the line has no room
static int cli_parts_batch_read(CliLeafParts *parts, unsigned long long *added)
{
    for (unsigned long long room = parts->stored.marked ? parts->stored.bytes : CLI_PARTS_BATCH;; room *= 2ULL)
    {
        while ((parts->capacity - parts->size) < room)
        {
            if (!cli_parts_text_grown(parts))
            {
                return 0;
            }
        }
        unsigned long long got = 0ULL;
        if (!cli_parts_bytes_read(parts, room, &got))
        {
            return 0;
        }
        const char *const last = ((got != 0ULL) && !parts->ended)
                                     ? EMBED_CALL(text_byte.last, TextByteCfg, .text = parts->text + parts->size,
                                                  .length_value = got, .byte = '\n')
                                     : EMBED_NULL;
        // the last line end is in the batch, and the line after it comes again with the next one
        *added = (last != EMBED_NULL) ? ((unsigned long long)(last - (parts->text + parts->size)) + 1ULL) : got;
        if (parts->ended || (last != EMBED_NULL))
        {
            parts->from += *added;
            return 1;
        }
    }
}

// The text of the stored part read into the cell after the text there: 1, or 0 where the text has other bytes
static int cli_parts_stored_text(CliLeafParts *parts, int *ended)
{
    const CliLongPartRead *const stored = &parts->stored;
    char *const there = parts->text + parts->size;
    unsigned long long got = 0ULL;
    *ended = 0;
    if (parts->opened)
    {
        if (!cli_parts_lines_read(parts, stored->bytes, &got, ended))
        {
            return 0;
        }
    }
    else if (!platform_file_read_at(parts->full, parts->from, there, stored->bytes, &got))
    {
        return 0;
    }
    return (got == stored->bytes) &&
           (EMBED_CALL(cli_leaves_hash, CliLeavesTextCtx, .text = there, .size = got) == stored->leaves.hash);
}

// The next part put after those there with the leaves that the walk of the file kept. 1, or 0 where it kept none of
// this text, and the colorer then reads it
static int cli_parts_batch_stored(CliLeafParts *parts)
{
    CliLongPartRead *const stored = &parts->stored;
    CliLeafRead *const read = &parts->read;
    stored->full = parts->full;
    stored->line = read->lines;
    if ((parts->source != EMBED_NULL) || !cli_long_part_read(stored) ||
        !cellul.eq(&(CatenaFinitaCfg){.src = stored->entered, .other = parts->state, .cap = CLI_SYMBOLS_STATE}))
    {
        return 0;
    }
    while ((parts->capacity - parts->size) < stored->bytes)
    {
        if (!cli_parts_text_grown(parts))
        {
            return 0;
        }
    }
    int ended = 0;
    read->count = parts->kept;
    if (!cli_parts_stored_text(parts, &ended) || !cli_leaves_room(read, stored->leaves.count))
    {
        return 0;
    }
    unsigned char *const packed = g_platform_guard->temporary_buf_alloc(stored->leaves.bytes, g_code_owner);
    const int leaved = (packed != EMBED_NULL) && cli_long_leaves_read(stored->file, &stored->leaves, packed);
    if (leaved)
    {
        read->text = parts->text;
        read->base = parts->size;
        read->cut |= cli_leaves_cut(parts->text + parts->size, stored->bytes);
        cli_leaves_unpacked(packed, stored->leaves.bytes, read);
        parts->from += stored->bytes;
        parts->size += stored->bytes;
        parts->ended = ended;
        parts->kept = read->count;
        read->size = parts->size;
        (void)cellul.copy(&(CatenaFinitaCfg){.dst = parts->state, .src = stored->left, .cap = CLI_SYMBOLS_STATE});
    }
    g_platform_guard->buf_release(packed, g_code_owner);
    return leaved;
}

// one batch of lines read, and its leaves put after those there: 1, or 0 where the text or the leaves had no room
static int cli_parts_batch_leaved(CliLeafParts *parts)
{
    unsigned long long added = 0ULL;
    if (cli_parts_batch_stored(parts))
    {
        return 1;
    }
    if (!cli_parts_batch_read(parts, &added))
    {
        return 0;
    }
    (void)EMBED_ATOMIC_ADD_64(&s_parts_bytes, added);
    CliLeafRead *const read = &parts->read;
    read->text = parts->text;
    read->count = parts->kept;
    read->names = &parts->names;
    // the colorer reads a copy of the batch, and its first line is at the byte `base` of the text
    read->first = EMBED_NULL;
    read->base = parts->size;
    const int leaved = (added == 0ULL) || EMBED_CALL(cli_symbols_path_read_languages_text_internal.leaves_in,
                                                     CliSymbolsPathReadLanguagesTextCtx, .path = parts->path,
                                                     .state = parts->state, .text = parts->text + parts->size,
                                                     .size = added, .each_leaves_each = cli_symbols_leaves_line,
                                                     .context = read, .more = !parts->ended, .ended = parts->state);
    parts->size += added;
    read->size = parts->size;
    parts->kept = read->count;
    return leaved && !read->refused;
}

// The directive on the line from the leaf `role` to before `end` scanned. Each arm of a condition starts at the depth
// that the condition started at
static void cli_parts_directive_scanned(CliLeafParts *parts, unsigned int role)
{
    const unsigned long long is = parts->read.leaf[role].is;
    if ((is & (CLI_LEAF_IF | CLI_LEAF_IFDEF | CLI_LEAF_IFNDEF)) != 0u)
    {
        if (parts->conditions < CLI_EFFECT_DEPTH)
        {
            parts->outer[parts->conditions] = parts->depth;
        }
        parts->conditions += 1u;
    }
    else if (((is & (CLI_LEAF_ELIF | CLI_LEAF_ELSE)) != 0u) && (parts->conditions != 0u) &&
             (parts->conditions <= CLI_EFFECT_DEPTH))
    {
        parts->depth = parts->outer[parts->conditions - 1u];
    }
    else if ((is & CLI_LEAF_ENDIF) != 0u)
    {
        parts->conditions -= (parts->conditions != 0u) ? 1u : 0u;
    }
}

// one leaf of a line that is no directive's scanned: the regions that it opens and closes, and the statement it is in
static void cli_parts_leaf_scanned(CliLeafParts *parts, unsigned int leaf)
{
    const CliLeafRead *const read = &parts->read;
    if ((read->leaf[leaf].is & (CLI_LEAF_BLANK | CLI_LEAF_COMMENT)) != 0u)
    {
        return;
    }
    if (EMBED_CALL(cli_symbols_read_internal.leaf_has, CliSymbolsReadCtx, .read_read = read, .leaf = leaf,
                   .roles = CLI_LEAF_REGION | CLI_LEAF_OPEN))
    {
        parts->inside = (parts->depth == 0u) ? parts->heads : parts->inside;
        parts->depth += 1u;
        parts->pending = 1;
        return;
    }
    if (EMBED_CALL(cli_symbols_read_internal.leaf_has, CliSymbolsReadCtx, .read_read = read, .leaf = leaf,
                   .roles = CLI_LEAF_REGION | CLI_LEAF_CLOSE) &&
        (parts->depth > 0u))
    {
        parts->depth -= 1u;
        parts->pending = parts->depth != 0u;
        parts->heads = parts->heads && parts->pending;
        return;
    }
    if (parts->depth != 0u)
    {
        return;
    }
    const int ends = EMBED_CALL(cli_symbols_read_internal.leaf_has, CliSymbolsReadCtx, .read_read = read, .leaf = leaf,
                                .roles = CLI_LEAF_STATEMENT);
    const int heads = EMBED_CALL(cli_symbols_read_internal.leaf_has, CliSymbolsReadCtx, .read_read = read, .leaf = leaf,
                                 .roles = CLI_LEAF_DECLARES | CLI_LEAF_FUNCTION);
    parts->pending = !ends;
    parts->heads = !ends && (parts->heads || heads);
}

// The leaves after those scanned, a line at a time. A part can end before a line where no statement goes on. It can
// also end before a line of no function, where the part has CLI_PARTS_LEAVES leaves and no better place
static void cli_parts_scanned(CliLeafParts *parts)
{
    const CliLeaf *const leaf = parts->read.leaf;
    while (parts->scanned < parts->kept)
    {
        const unsigned int first = parts->scanned;
        const unsigned int line = leaf[first].line;
        unsigned int end = first;
        unsigned int role = JSON_NONE;
        unsigned int last = JSON_NONE;
        // a directive's leaf comes first on its line, after its blanks and its mark
        int leads = 1;
        for (; (end < parts->kept) && (leaf[end].line == line); end += 1u)
        {
            const unsigned long long is = leaf[end].is;
            role = (leads && (role == JSON_NONE) && ((is & CLI_LEAF_DIRECTIVE) != 0u)) ? end : role;
            leads = leads && ((is & (CLI_LEAF_BLANK | CLI_LEAF_KEYWORD)) != 0u);
            last = ((is & CLI_LEAF_BLANK) == 0u) ? end : last;
        }
        const int continued = (last != JSON_NONE) && ((leaf[last].is & CLI_LEAF_CONTINUED) != 0u);
        if (!parts->carried && (first != 0u))
        {
            parts->cut = !parts->pending ? first : parts->cut;
            // the head of a function stays with its body, because the head has the parameters
            const int function = (parts->depth == 0u) ? parts->heads : parts->inside;
            parts->forced = !function ? first : parts->forced;
        }
        const int directive = role != JSON_NONE;
        if (directive)
        {
            cli_parts_directive_scanned(parts, role);
        }
        for (unsigned int at = first; !directive && !parts->carried && (at < end); at += 1u)
        {
            cli_parts_leaf_scanned(parts, at);
        }
        parts->carried = continued && (directive || parts->carried);
        parts->scanned = end;
    }
}

// The last part of the reader dropped: the leaves and the bytes after it go to the start of their cells
static void cli_parts_dropped(CliLeafParts *parts)
{
    CliLeafRead *const read = &parts->read;
    const unsigned int count = read->count;
    if (count == 0u)
    {
        return;
    }
    const unsigned int rest = parts->kept - count;
    const unsigned long long bytes = (rest != 0u) ? read->leaf[count].from : parts->size;
    memor.move_down(
        &(MemoriaCfg){.dst = read->leaf, .src = read->leaf + count, .bytes = (embed_word)rest * EMBED_SIZEOF(CliLeaf)});
    for (unsigned int at = 0u; at < rest; at += 1u)
    {
        read->leaf[at].from -= bytes;
        read->leaf[at].to -= bytes;
    }
    memor.move_down(
        &(MemoriaCfg){.dst = parts->text, .src = parts->text + bytes, .bytes = (embed_word)(parts->size - bytes)});
    parts->size -= bytes;
    parts->kept = rest;
    parts->scanned -= count;
    parts->cut = 0u;
    parts->forced = 0u;
    read->passed += count;
    read->part += 1u;
    read->count = 0u;
}

int cli_leaf_parts_next(CliLeafParts *parts)
{
    cli_parts_dropped(parts);
    while (!parts->refused)
    {
        // a part that ended inside a region left the leaves after it with their scan done, and more come first
        if (parts->ended)
        {
            parts->read.count = parts->kept;
            return parts->kept != 0u;
        }
        parts->refused = !cli_parts_batch_leaved(parts);
        if (parts->refused)
        {
            break;
        }
        cli_parts_scanned(parts);
        const unsigned int cut = ((parts->cut == 0u) && (parts->kept >= CLI_PARTS_LEAVES)) ? parts->forced : parts->cut;
        if ((cut != 0u) && !parts->ended)
        {
            parts->read.count = cut;
            return 1;
        }
    }
    parts->read.count = 0u;
    return 0;
}

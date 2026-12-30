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
#include "symbols_effect_walk.h"
#include "text/text.h"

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
    CliPagesFollowRead lines = {
        .from = parts->read.lines, .to = 0xffffffffULL, .text = there, .capacity = room, .enough = room};
    if (!cli_pages_open_read(parts->full, &lines))
    {
        return 0;
    }
    *got = lines.size;
    parts->ended = lines.ended;
    // a line past the room comes with no bytes, and a larger cell can take it
    return 1;
}

// A batch of whole lines read into the cell after the text there, its bytes into `added`. The batch and the cell grow
// for a line longer than a batch. 1, or 0 where the text did not read or the line has no room
static int cli_parts_batch_read(CliLeafParts *parts, unsigned long long *added)
{
    for (unsigned long long room = CLI_PARTS_BATCH;; room *= 2ULL)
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

// one batch of lines read, and its leaves put after those there: 1, or 0 where the text or the leaves had no room
static int cli_parts_batch_leaved(CliLeafParts *parts)
{
    unsigned long long added = 0ULL;
    if (!cli_parts_batch_read(parts, &added))
    {
        return 0;
    }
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

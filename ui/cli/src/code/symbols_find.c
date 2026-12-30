// tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
// SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
// symbols_find.c: the calls of symbols_find.h, with the steps that only they take
#include "symbols_find.h"
#include "base/callback_cfg/callback_cfg.h"
#include "base/job_ring/job_ring.h"
#include "base/pool/pool.h"
#include "base/sort/sort.h"
#include "base/system_calls/command_line_base.h"
#include "../../../../includes/develop/code/symbols.h"
#include "text/edits.h"
#include "text/json_tree/json_tree.h"
#include "text/messages/messages.h"
#include "text/sift.h"
#include "text/text.h"
#include "../builds/compile_db.h"
#include "../editor/files.h"
#include "../editor/pages_follow.h"
#include "embed_dispatch_layout.h"
#include "symbols_internal.h"
#include "symbols_tree.h"

#define CLI_SYMBOL_LINE_FILE_MAX (1ULL << 20u)

// the declaration's own line, `line` counted from 0 in the file at `path`, without the whitespace at either end and
// cut to CLI_SYMBOL_LINE_MAX bytes. A file without that line, or a file the call cannot read, gives nothing. A file
// past CLI_SYMBOL_LINE_FILE_MAX gives nothing too, and the call does not read it
void symbols_find_line_write(const SymbolsFindCtx *args)
{
    const char *path = args->path;
    VerbaLinea *out = args->out;
    unsigned long long size = 0ULL;
    if (!platform_file_size(path, &size) || (size > CLI_SYMBOL_LINE_FILE_MAX))
    {
        return;
    }
    const unsigned char *const bytes = EMBED_CALL(path_internal.file_alloc, CommandLinePathCtx, .path = path,
                                                  .size_pointer = &size, .owner = g_code_owner);
    if (bytes == EMBED_NULL)
    {
        return;
    }
    unsigned long long start = 0ULL;
    unsigned int counted = 0u;
    while ((counted < args->line) && (start < size))
    {
        start = EMBED_CALL(platform_text_at.line_at, TextAtCfg, .text = (const char *)bytes, .at = start, .size = size)
                    .next;
        counted += 1u;
    }
    unsigned long long end = start;
    if (counted == args->line)
    {
        end = EMBED_CALL(text_at_size_classes.to_any, TextAtSizeClassesCfg, .text = (const char *)bytes, .at = end,
                         .size = size, .set = "\n");
    }
    end = (start + EMBED_CALL(text_at_size_classes.back_end, TextAtSizeClassesCfg,
                              .text = (const char *)(bytes + start), .at = end - start, .set = "\r \t"));
    start = EMBED_CALL(text_at_size_classes.end_any, TextAtSizeClassesCfg, .text = (const char *)bytes, .at = start,
                       .size = end, .set = " \t");
    const unsigned long long length = ((end - start) < CLI_SYMBOL_LINE_MAX) ? (end - start) : CLI_SYMBOL_LINE_MAX;
    EMBED_CALL(json_tree_length_out.lossy, JsonTreeLengthOutCfg, .out = out, .text_bytes = bytes + start,
               .length = length);
    g_platform_guard->buf_release((void *)(embed_word)bytes, g_code_owner);
}

// the bytes of `text` through the end of its line `lines`, counted from 1, into `end_out`. The line ends found
static unsigned int symbols_lines_passed(const char *text, unsigned long long size, unsigned int lines,
                                         unsigned long long *end_out)
{
    unsigned long long at = 0ULL;
    unsigned int passed = 0u;
    while ((passed < lines) && (at < size))
    {
        const char *const end = cellul.chr(&(CatenaFinitaCfg){.src = text + at, .cap = size - at, .byte = '\n'});
        passed += (end != EMBED_NULL) ? 1u : 0u;
        // a line end that chr finds is inside the text
        at = (end != EMBED_NULL) ? ((unsigned long long)(end - text) + 1ULL) : size;
    }
    *end_out = at;
    return passed;
}

char *symbols_find_lines_alloc(const char *path, unsigned int line, unsigned int lines, unsigned long long *size_out)
{
    *size_out = 0ULL;
    char *const text = g_platform_guard->temporary_buf_alloc(CLI_SYMBOL_LINES_MAX + FILE_SLACK, g_code_owner);
    // the branch of an open text counts the lines with its edits, and those are not in the file yet
    CliPagesFollowRead opened = {.from = line,
                                 .to = (unsigned long long)line + lines,
                                 .text = text,
                                 .capacity = CLI_SYMBOL_LINES_MAX,
                                 .enough = CLI_SYMBOL_LINES_MAX};
    if ((text != EMBED_NULL) && cli_pages_open_read(path, &opened))
    {
        *size_out = opened.size;
        return text;
    }
    unsigned long long from = 0ULL;
    unsigned long long got = 0ULL;
    unsigned int passed = 0u;
    int read = (text != EMBED_NULL);
    int placed = 0;
    while (read && !placed)
    {
        read = EMBED_CALL(path_from_internal.file_read_at, PathFromCtx, .path = path, .from = from,
                          .bytes_bytes = (unsigned char *)text, .count_u64 = CLI_SYMBOL_LINES_MAX, .got = &got);
        placed = passed == line;
        if (!read || placed)
        {
            continue;
        }
        unsigned long long end = 0ULL;
        passed += symbols_lines_passed(text, got, line - passed, &end);
        from += end;
        read = (got != 0ULL);
        // a window that the file ends in has the lines already, and the call reads nothing again for them
        placed = read && (passed == line) && (got < CLI_SYMBOL_LINES_MAX);
        if (placed)
        {
            got -= end;
            memor.move_down(&(MemoriaCfg){.dst = text, .src = text + end, .bytes = got});
        }
    }
    if (!read)
    {
        g_platform_guard->buf_release(text, g_code_owner);
        return EMBED_NULL;
    }
    (void)symbols_lines_passed(text, got, lines, size_out);
    return text;
}

int symbols_find_name_in_file(const char *path, const char *name, unsigned long long length)
{
    unsigned long long size = 0ULL;
    if ((length == 0ULL) || !platform_file_size(path, &size) || (size < length))
    {
        return 0;
    }
    // two windows share the bytes of a name less one, and thus a name over their edge is whole in the second
    const unsigned long long window = (size < CLI_SYMBOL_FIND_WINDOW) ? size : CLI_SYMBOL_FIND_WINDOW;
    char *const text = g_platform_guard->temporary_buf_alloc(window + FILE_SLACK, g_code_owner);
    int found = text == EMBED_NULL;
    unsigned long long from = 0ULL;
    int more = !found;
    while (more)
    {
        unsigned long long got = 0ULL;
        unsigned long long at = 0ULL;
        more = EMBED_CALL(path_from_internal.file_read_at, PathFromCtx, .path = path, .from = from,
                          .bytes_bytes = (unsigned char *)text, .count_u64 = window, .got = &got) &&
               (got >= length);
        found = more && EMBED_CALL(text_size_at.find, TextSizeAtCfg, .text = text, .length_value = got,
                                   .required = name, .size = length, .at_pointer = &at);
        more = more && !found && (got == window) && (window > (length - 1ULL));
        from += window - (length - 1ULL);
    }
    g_platform_guard->buf_release(text, g_code_owner);
    return found;
}

// two runs of bytes in two stored files' cells ordered by their first difference over the shorter
int symbols_find_bytes_order(const SymbolsFindCtx *args)
{
    unsigned int bytes = args->bytes;
    const embed_iword order = g_platform_guard->movable_buf_compare(&(CarcerMovableCfg){.cell = args->one->cell,
                                                                                        .other_cell = args->other->cell,
                                                                                        .offset = args->one_at,
                                                                                        .other_offset = args->other_at,
                                                                                        .bytes = bytes});
    return (order > 0) - (order < 0);
}

// two texts in two stored files' cells ordered: a text with its terminator differs from another there at the latest
int symbols_find_text_order(const SymbolsFindCtx *args)
{
    const embed_word measured =
        g_platform_guard->movable_buf_measure(&(CarcerMovableCfg){.cell = args->one->cell, .offset = args->one_at});
    const embed_word theirs =
        g_platform_guard->movable_buf_measure(&(CarcerMovableCfg){.cell = args->other->cell, .offset = args->other_at});
    const embed_word shorter = (measured < theirs) ? measured : theirs;
    // a stored text is below what an unsigned int counts
    const int order = EMBED_CALL(symbols_find_bytes_order, SymbolsFindCtx, .one = args->one, .one_at = args->one_at,
                                 .other = args->other, .other_at = args->other_at, .bytes = (unsigned int)shorter);
    if (order != 0)
    {
        return order;
    }
    if (measured < theirs)
    {
        return -1;
    }
    if (measured > theirs)
    {
        return 1;
    }
    return 0;
}

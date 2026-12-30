// tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
// SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
// view_copy.c: the calls of view_copy.h, with the steps that only they take
#include "view_copy.h"
#include "base/callback_cfg/callback_cfg.h"
#include "base/job_ring/job_ring.h"
#include "base/pool/pool.h"
#include "base/system_calls/command_line_base.h"
#include "platform/platform_services.h"
#include "base/system_calls/command_line_base_calls.h"
#include "../../../../includes/develop/code/symbols.h"
#include "../../../../includes/develop/editor/view.h"
#include "../../../../includes/develop/servers/servers_internal.h"
#include "../command_line/command_line_entry.h"
#include "../plugins/plugins_calls.h"
#include "text/edits.h"
#include "text/json_tree/json_tree.h"
#include "text/messages/messages.h"
#include "text/regexp/regexp.h"
#include "text/text.h"
#include "../preview/preview.h"
#include "../remote/remote_views.h"
#include "ascii_persona_bitorum/ascii_persona_bitorum.h"
#include "document_internal.h"
#include "editorconfig.h"
#include "embed_types.h"
#include "pages.h"
#include "view_cursors.h"
#include "view_edits.h"
#include "view_find.h"
#include "view_folds.h"
#include "view_keys.h"
#include "view_lines.h"
#include "view_pairs.h"
#include "view_rows.h"
#include "view_sort.h"
#include "view_types.h"
#include "view_units.h"
#include "vim.h"

EMBED_INLINE void view_copied_span(const CliView *view, const CliStoredText *one, const CliViewCursor *cursor,
                                   int lines, Position *from, Position *to);
EMBED_INLINE unsigned long long view_copied_units(const CliView *view, const CliStoredText *one, Position from,
                                                  Position to, int put);
EMBED_INLINE int view_copied_read(const ViewCtx *args);
static void view_copied_job(void *context);

// The span that `cursor` copies: its selection, or where `lines` its whole line and its line end. The text's last line
// has no line end. `one` is the text where the store has it whole, and EMBED_NULL for a paged text
EMBED_INLINE void view_copied_span(const CliView *view, const CliStoredText *one, const CliViewCursor *cursor,
                                   int lines, Position *from, Position *to)
{
    const int anchored = EMBED_CALL(view_before, ViewCtx, .one = cursor->anchor, .other = cursor->cursor);
    *from = anchored ? cursor->anchor : cursor->cursor;
    *to = anchored ? cursor->cursor : cursor->anchor;
    if (lines)
    {
        unsigned long long start = 0ULL;
        unsigned long long length = 0ULL;
        unsigned long long count = 0ULL;
        if (one == EMBED_NULL)
        {
            count = view_lines(&(ViewCtx){.view_read = view});
            // the count of the units alone is of use, and their cell goes back
            unsigned short *const units = view_units_alloc(
                &(ViewCtx){.view_read = view, .line = cursor->cursor.line, .capacity_pointer = &length});
            g_platform_guard->buf_release(units, g_views_owner);
        }
        else
        {
            count = one->lines.lines;
            view_line_place(one, cursor->cursor.line, &start, &length);
        }
        *from = (Position){cursor->cursor.line, 0ULL};
        *to = ((cursor->cursor.line + 1ULL) < count) ? (Position){cursor->cursor.line + 1ULL, 0ULL}
                                                     : (Position){cursor->cursor.line, length};
    }
}

// Whether the cursor at `at` of the `cursors` in order copies a span. With `lines`, it copies its line where the cursor
// before it is on another line. Else it copies its selection where that is not empty
int view_copied_takes(const CliViewCursor *cursors, unsigned int at, int lines)
{
    if (lines)
    {
        return (at == 0u) || (cursors[at].cursor.line != cursors[at - 1u].cursor.line);
    }
    return (cursors[at].cursor.line != cursors[at].anchor.line) || (cursors[at].cursor.col != cursors[at].anchor.col);
}

// a part of a span of a paged text, its units added to the count in `context`
static void view_copied_counted(const ViewSpanPart *part)
{
    // Explicit cast reads the context as the count that view_copied_units gave
    unsigned long long *const count = (unsigned long long *)part->context;
    *count += view_text_units(part->text, part->size);
}

// a part of a span of a paged text put on the clipboard, with its line end
static void view_copied_put(const ViewSpanPart *part)
{
    // The clipboard has text that another program reads, and a byte that starts no whole character goes as U+FFFD
    unsigned long long from = 0ULL;
    for (unsigned long long at = 0ULL; at < part->size;)
    {
        unsigned long long bytes = 0ULL;
        (void)EMBED_CALL(platform_text_at.character, TextAtCfg, .text = part->text, .size = part->size, .at = at,
                         .length = &bytes);
        if (view_byte_alone(part->text + at, bytes))
        {
            (void)clipboard_units_append_text(&(SizeTextCtx){.text = part->text + from, .size = at - from});
            (void)clipboard_units_append_text(&(SizeTextCtx){.text = "\xef\xbf\xbd", .size = 3ULL});
            from = at + 1ULL;
        }
        at += bytes;
    }
    (void)clipboard_units_append_text(&(SizeTextCtx){.text = part->text + from, .size = part->size - from});
    if (part->ends)
    {
        (void)clipboard_units_break(&(ClipboardUnitsCtx){.count = 0ULL});
    }
}

// The units of the span from `from` to `to` of the text of `view`. `one` is that text where the store has it whole. The
// units go on the clipboard where `put`, with a line end between the lines. Returns how many units the span has
EMBED_INLINE unsigned long long view_copied_units(const CliView *view, const CliStoredText *one, Position from,
                                                  Position to, int put)
{
    unsigned long long count = 0ULL;
    if (one == EMBED_NULL)
    {
        (void)view_span_paged(view, (const Position[2]){from, to}, put ? &view_copied_put : &view_copied_counted,
                              &count);
        return count;
    }
    for (unsigned long long line = from.line; line <= to.line; line += 1ULL)
    {
        unsigned long long start = 0ULL;
        unsigned long long length = 0ULL;
        view_line_place(one, line, &start, &length);
        const unsigned long long first = (line == from.line) ? from.col : 0ULL;
        const unsigned long long end = (line == to.line) ? to.col : length;
        count += (end > first) ? (end - first) : 0ULL;
        if (put)
        {
            (void)clipboard_units_append(
                &(CarcerMovableCfg){.cell = one->lines.units,
                                    .offset = (start + first) * EMBED_SIZEOF(unsigned short),
                                    .bytes = ((end > first) ? (end - first) : 0ULL) * EMBED_SIZEOF(unsigned short)});
        }
        if (put && (line < to.line))
        {
            (void)clipboard_units_break(&(ClipboardUnitsCtx){.count = 0ULL});
        }
    }
    return count;
}

EMBED_INLINE int view_copied_read(const ViewCtx *args)
{
    const CliView *const view = args->view;
    // the pages have the lines of a paged text, and its record in the store has none of them
    const CliStoredText *const one =
        view->paged ? EMBED_NULL : EMBED_CALL(cli_document_key_internal.store, CliDocumentKeyCtx, .key = view->key);
    if (!view->paged && ((one == EMBED_NULL) || (one->lines.lines == 0u)))
    {
        return 0;
    }
    // Every cursor in the order of the text. Where each selection is empty, each cursor's line goes, a line once. Else
    // each selection that is not empty goes, with a line end between them
    CliViewCursor own = {view->cursor, view->anchor, 0ULL, 0};
    CliViewCursor *const ordered =
        (view->others_count != 0u) ? EMBED_CALL(view_cursors_ordered, ViewCtx, .view = args->view) : EMBED_NULL;
    const CliViewCursor *const cursors = (ordered != EMBED_NULL) ? ordered : &own;
    const unsigned int count = (ordered != EMBED_NULL) ? view->others_count + 1u : 1u;
    int lines = 1;
    for (unsigned int at = 0u; at < count; at += 1u)
    {
        lines = lines && !view_copied_takes(cursors, at, 0);
    }
    unsigned long long units = 0ULL;
    unsigned long long breaks = 0ULL;
    unsigned int spans = 0u;
    for (unsigned int at = 0u; at < count; at += 1u)
    {
        Position from;
        Position to;
        if (view_copied_takes(cursors, at, lines))
        {
            view_copied_span(args->view, one, &cursors[at], lines, &from, &to);
            units += view_copied_units(view, one, from, to, 0);
            breaks += (to.line - from.line) + (((spans != 0u) && !lines) ? 1ULL : 0ULL);
            spans += 1u;
        }
    }
    int taken = clipboard_units_take(&(ClipboardUnitsCtx){.count = units, .breaks = breaks});
    spans = 0u;
    for (unsigned int at = 0u; taken && (at < count); at += 1u)
    {
        Position from;
        Position to;
        if (view_copied_takes(cursors, at, lines))
        {
            if ((spans != 0u) && !lines)
            {
                (void)clipboard_units_break(&(ClipboardUnitsCtx){.count = 0ULL});
            }
            view_copied_span(args->view, one, &cursors[at], lines, &from, &to);
            (void)view_copied_units(view, one, from, to, 1);
            spans += 1u;
        }
    }
    view_copied_span(args->view, one, &own, lines, args->from_pointer, args->to_pointer);
    g_platform_guard->buf_release(ordered, g_views_owner);
    taken = taken && clipboard_units_put(&(ClipboardUnitsCtx){.count = 0ULL});
    return taken;
}

// the copy, as a job of the store
static void view_copied_job(void *context)
{
    // Explicit cast reads the context as the call that the caller gave
    ViewStoreCall *const call = (ViewStoreCall *)context;
    call->answer = view_copied_read(call->args);
}

// This function puts the selection on the system's clipboard. Where no selection is, it puts the cursor's line and
// its line end. The clipboard reads each line's span from the text's cell, and puts its own line end between lines. It
// writes the span it put into `from_pointer` and `to_pointer`. It gives 1, or 0 where the clipboard took nothing.
//
// The read runs as a job of the store. The read of a paged text takes its lines from the pages, and stays out of it. A
// long selection goes to a worker, and the call then ends before the clipboard has the text (pages_taken.h)
int view_copied(const ViewCtx *args)
{
    const CliView *const view = args->view;
    if (view->paged && (view->others_count == 0u))
    {
        const CliViewCursor own = {view->cursor, view->anchor, 0ULL, 0};
        view_copied_span(view, EMBED_NULL, &own, 0, args->from_pointer, args->to_pointer);
        if (pages_copied_begin(&(PagesTakenCfg){.key = view->key, .from = *args->from_pointer, .to = *args->to_pointer},
                               command_line_clipboard_text_write))
        {
            return 1;
        }
    }
    pages_copied_stopped();
    if (view->paged)
    {
        return view_copied_read(args);
    }
    ViewStoreCall call = {args, 0};
    cli_document_run(view_copied_job, &call);
    return call.answer;
}

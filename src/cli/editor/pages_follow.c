// tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
// SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
// pages_follow.c: the list of the edits of a paged text
#include "pages_follow.h"
#include "embed_types.h"

// `edit` joined to `last`, the one before it, as one edit that covers both. The lines of `edit` count after `last`
static void pages_edit_joined(CliPagesEdit *last, const CliPagesEdit *edit)
{
    const unsigned long long from = (edit->from < last->from) ? edit->from : last->from;
    const unsigned long long after = last->from + last->lines;
    const unsigned long long end = (edit->to > after) ? edit->to : after;
    // the end goes back over `last` for the lines before both, and on over `edit` for the lines after both
    const unsigned long long to = (end + last->to) - after;
    const unsigned long long lines = ((end + edit->from + edit->lines) - edit->to) - from;
    *last = (CliPagesEdit){from, to, lines};
}

void cli_pages_edit_listed(CliPagesEdits *edits, const CliPagesEdit *edit)
{
    CliPagesEdit *const last = (edits->count != 0u) ? &edits->edit[edits->count - 1u] : EMBED_NULL;
    const int touches = (last != EMBED_NULL) && (edit->from <= (last->from + last->lines)) && (edit->to >= last->from);
    if (touches || (edits->count == CLI_PAGES_EDITS))
    {
        pages_edit_joined(last, edit);
        return;
    }
    edits->edit[edits->count] = *edit;
    edits->count += 1u;
}

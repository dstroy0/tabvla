// tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
// SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
// symbols_long_marks.c: the marks of a long file, and the declarations between them (symbols_long_marks.h)
#include "symbols_long_marks.h"
#include "symbols_internal.h"

// The cell `cell` of `used` bytes, in one with room for `bytes` with the old one given back. EMBED_NULL, with nothing
// changed, where the cells cannot meet it
static void *long_grown(void *cell, unsigned long long used, unsigned long long bytes)
{
    void *const grown = g_platform_guard->temporary_buf_alloc(bytes, g_code_owner);
    if (grown != EMBED_NULL)
    {
        memor.cpy(&(MemoriaCfg){.dst = grown, .src = cell, .bytes = (embed_word)used});
        g_platform_guard->buf_release(cell, g_code_owner);
    }
    return grown;
}

// `state` among the states of `marks`, put there where none is the same. Its place goes into `place`. 1, or 0 where the
// cells cannot meet it
static int long_state_placed(CliLongMarks *marks, const char *state, unsigned int *place)
{
    for (unsigned int at = 0u; at < marks->used;)
    {
        const char *const one = marks->states + at;
        if (cellul.eq(&(CatenaFinitaCfg){.src = one, .other = state, .cap = CLI_SYMBOLS_STATE}))
        {
            *place = at;
            return 1;
        }
        // a state is below CLI_SYMBOLS_STATE bytes
        at += (unsigned int)cellul.len(&(CatenaFinitaCfg){.src = one, .cap = CLI_SYMBOLS_STATE}) + 1u;
    }
    const unsigned int length =
        (unsigned int)cellul.len(&(CatenaFinitaCfg){.src = state, .cap = CLI_SYMBOLS_STATE}) + 1u;
    // the compare can read some bytes past the end of the last state, and the cell has them
    const unsigned int needed = marks->used + length + FILE_SLACK;
    if (needed > marks->room)
    {
        char *const grown = (char *)long_grown(marks->states, marks->used, 2ULL * needed);
        if (grown == EMBED_NULL)
        {
            return 0;
        }
        marks->states = grown;
        marks->room = 2u * needed;
    }
    memor.cpy(&(MemoriaCfg){.dst = marks->states + marks->used, .src = state, .bytes = length});
    *place = marks->used;
    marks->used += length;
    return 1;
}

int cli_long_marks_begun(CliLongMarks *marks, unsigned int capacity, unsigned int room)
{
    const unsigned int cells = (capacity > 64u) ? capacity : 64u;
    const unsigned int bytes = ((room > CLI_SYMBOLS_STATE) ? room : CLI_SYMBOLS_STATE) + FILE_SLACK;
    *marks = (CliLongMarks){.capacity = cells, .room = bytes};
    marks->mark =
        g_platform_guard->temporary_buf_alloc((unsigned long long)cells * EMBED_SIZEOF(*marks->mark), g_code_owner);
    marks->states = g_platform_guard->temporary_buf_alloc(bytes, g_code_owner);
    if ((marks->mark == EMBED_NULL) || (marks->states == EMBED_NULL))
    {
        cli_long_marks_released(marks);
        return 0;
    }
    marks->mark[0] = (CliLongMark){.due = 1};
    marks->count = 1u;
    return long_state_placed(marks, "root", &marks->mark[0].state);
}

void cli_long_marks_released(CliLongMarks *marks)
{
    g_platform_guard->buf_release(marks->mark, g_code_owner);
    g_platform_guard->buf_release(marks->states, g_code_owner);
    *marks = (CliLongMarks){0};
}

unsigned int cli_long_marks_due(const CliLongMarks *marks)
{
    unsigned int at = 0u;
    while ((at < marks->count) && !marks->mark[at].due)
    {
        at += 1u;
    }
    return at;
}

int cli_long_marks_walked(CliLongMarks *marks, unsigned int at, unsigned int to, int ended, const char *state,
                          unsigned long long bytes, const CliLongLeaves *leaves)
{
    unsigned int place = 0u;
    marks->mark[at].due = 0;
    marks->mark[at].leaves = (leaves != EMBED_NULL) ? *leaves : (CliLongLeaves){0};
    marks->mark[at].bytes = bytes;
    if (ended)
    {
        marks->count = at + 1u;
        return 1;
    }
    if (!long_state_placed(marks, state, &place))
    {
        return 0;
    }
    const unsigned int next = at + 1u;
    if ((next < marks->count) && (marks->mark[next].line <= to))
    {
        marks->mark[next].due = marks->mark[next].due || (marks->mark[next].state != place);
        marks->mark[next].state = place;
        return 1;
    }
    // a text that gets a line at a time would else have a mark for each of them
    if ((at != 0u) && (next == marks->count) && ((marks->mark[at - 1u].bytes + bytes) <= CLI_LONG_PART))
    {
        // the leaves of the two are not in one place, and a reader colors the part
        marks->mark[at - 1u].leaves.bytes = 0u;
        marks->mark[at - 1u].bytes += bytes;
        marks->mark[at] = (CliLongMark){.line = to, .state = place, .due = 1};
        return 1;
    }
    if (marks->count == marks->capacity)
    {
        const unsigned long long used = (unsigned long long)marks->count * EMBED_SIZEOF(*marks->mark);
        CliLongMark *const grown = (CliLongMark *)long_grown(marks->mark, used, 2ULL * used);
        if (grown == EMBED_NULL)
        {
            return 0;
        }
        marks->mark = grown;
        marks->capacity *= 2u;
    }
    memor.move_up(&(MemoriaCfg){.dst = marks->mark + next + 1u,
                                .src = marks->mark + next,
                                .bytes = (embed_word)(marks->count - next) * EMBED_SIZEOF(*marks->mark)});
    marks->mark[next] = (CliLongMark){.line = to, .state = place, .due = 1};
    marks->count += 1u;
    return 1;
}

void cli_long_marks_edited(CliLongMarks *marks, const CliPagesEdit *edit)
{
    unsigned int kept = 0u;
    unsigned int within = 0u;
    for (unsigned int at = 0u; at < marks->count; at += 1u)
    {
        CliLongMark mark = marks->mark[at];
        if (mark.line <= edit->from)
        {
            within = kept;
        }
        else if (mark.line < edit->to)
        {
            continue;
        }
        else
        {
            // the lines of a text that the tree reads are below 2^32
            mark.line = (unsigned int)((mark.line + edit->lines) - (edit->to - edit->from));
        }
        marks->mark[kept] = mark;
        kept += 1u;
    }
    marks->count = kept;
    marks->mark[within].due = 1;
    marks->mark[within].leaves.bytes = 0u;
}

// the first of the first `count` declarations of `walk` at the line `line` or past it, or `count`
static unsigned int long_declared_at(const CliTreeWalk *walk, unsigned int count, unsigned long long line)
{
    unsigned int from = 0u;
    unsigned int to = count;
    while (from < to)
    {
        const unsigned int middle = from + ((to - from) / 2u);
        const int before = walk->read_symbols[middle].line < line;
        from = before ? (middle + 1u) : from;
        to = before ? to : middle;
    }
    return from;
}

void cli_long_declared_edited(CliTreeWalk *walk, const CliPagesEdit *edit)
{
    const unsigned long long last = edit->from + ((edit->lines != 0ULL) ? (edit->lines - 1ULL) : 0ULL);
    for (unsigned int at = long_declared_at(walk, walk->read_count, edit->from); at < walk->read_count; at += 1u)
    {
        const unsigned long long line = walk->read_symbols[at].line;
        const unsigned long long moved = (line >= edit->to) ? ((line + edit->lines) - (edit->to - edit->from))
                                         : (line < last)    ? line
                                                            : last;
        // the lines of a text that the tree reads are below 2^32
        walk->read_symbols[at].line = (unsigned int)moved;
    }
}

int cli_long_declared_joined(CliTreeWalk *walk, unsigned int before, unsigned int from, unsigned int to)
{
    const unsigned int first = long_declared_at(walk, before, from);
    if (first == before)
    {
        return 1;
    }
    const unsigned int last = long_declared_at(walk, before, to);
    const unsigned int count = walk->read_count - before;
    const embed_word bytes = (embed_word)count * EMBED_SIZEOF(CliDeclaration);
    const embed_word after = (embed_word)(before - last) * EMBED_SIZEOF(CliDeclaration);
    CliDeclaration *const joined =
        (count != 0u) ? g_platform_guard->temporary_buf_alloc(bytes, g_code_owner) : EMBED_NULL;
    if ((count != 0u) && (joined == EMBED_NULL))
    {
        return 0;
    }
    CliDeclaration *const declared = walk->read_symbols;
    memor.cpy(&(MemoriaCfg){.dst = joined, .src = declared + before, .bytes = bytes});
    // the declarations after the part go up or down to the end of the ones that take its place
    const MemoriaCfg moved = {.dst = declared + first + count, .src = declared + last, .bytes = after};
    if ((first + count) > last)
    {
        memor.move_up(&moved);
    }
    else
    {
        memor.move_down(&moved);
    }
    memor.cpy(&(MemoriaCfg){.dst = declared + first, .src = joined, .bytes = bytes});
    g_platform_guard->buf_release(joined, g_code_owner);
    walk->read_count = first + count + (before - last);
    return 1;
}

unsigned long long cli_long_cut(const char *text, unsigned long long size, int ends)
{
    const int whole = ends && (size < (2ULL * CLI_LONG_PART));
    unsigned long long cut = (whole || (size < CLI_LONG_PART)) ? size : CLI_LONG_PART;
    while ((cut != 0ULL) && (text[cut - 1ULL] != '\n'))
    {
        cut -= 1ULL;
    }
    if (cut != 0ULL)
    {
        return cut;
    }
    const char *const newline = (const char *)memor.chr(&(MemoriaCfg){.src = text, .val = '\n', .bytes = size});
    if (newline != EMBED_NULL)
    {
        return (unsigned long long)(newline - text) + 1ULL;
    }
    return ends ? size : 0ULL;
}

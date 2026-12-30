// tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
// SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
// pages_starts.c: the indexes of long files that wait for the open of their file
#include "pages_starts.h"
#include "base/pool/pool.h"
#include "base/system_calls/command_line_base_calls.h"
#include "document_internal.h"

// the files whose index waits at most, as many as the texts that can be open
#define PAGES_STARTS_MAX 64u

// An index that waits: its file with the stamp, and a movable cell with the bytes of the starts and then their lines.
// `put` is its number among the puts, 0 for a place with none, and the least one is the oldest
typedef struct
{
    unsigned long long put;
    char full[PLATFORM_PATH_BYTES];
    unsigned long long stamp;
    const CarcerMovableEntry *cell;
    unsigned long long count;
    unsigned long long lines;
    unsigned long long size;
    int mixed;
    int crlf;
} PagesStarts;

typedef struct
{
    PagesStarts place[PAGES_STARTS_MAX];
    unsigned long long puts;
} PagesStartsCtx;

static PagesStartsCtx s_starts;

// the place of the file at `full`, or EMBED_NULL
static PagesStarts *starts_at(const char *full)
{
    for (unsigned int at = 0u; at < PAGES_STARTS_MAX; at += 1u)
    {
        PagesStarts *const one = &s_starts.place[at];
        if ((one->put != 0ULL) &&
            cellul.eq(&(CatenaFinitaCfg){.src = one->full, .other = full, .cap = PLATFORM_PATH_BYTES}))
        {
            return one;
        }
    }
    return EMBED_NULL;
}

void cli_pages_starts_put(const char *full, unsigned long long stamp, const FilePageStarts *starts)
{
    PagesStarts *one = starts_at(full);
    for (unsigned int at = 0u; (one == EMBED_NULL) && (at < PAGES_STARTS_MAX); at += 1u)
    {
        one = (s_starts.place[at].put == 0ULL) ? &s_starts.place[at] : EMBED_NULL;
    }
    if (one == EMBED_NULL)
    {
        one = &s_starts.place[0];
        for (unsigned int at = 1u; at < PAGES_STARTS_MAX; at += 1u)
        {
            one = (s_starts.place[at].put < one->put) ? &s_starts.place[at] : one;
        }
    }
    (void)g_platform_guard->movable_buf_release(one->cell, g_editor_owner);
    one->cell = EMBED_NULL;
    one->put = 0ULL;
    VerbaLinea path = {one->full, EMBED_SIZEOF(one->full), 0ULL};
    mmgr_line_put(&path, full);
    if (!starts->known || (stamp == 0ULL) || (mmgr_line_finish(&path) == 0ULL))
    {
        return;
    }
    const embed_word bytes = (embed_word)starts->count * EMBED_SIZEOF(*starts->at);
    one->cell = g_platform_guard->movable_buf_alloc(2u * bytes, g_editor_owner);
    if (one->cell == EMBED_NULL)
    {
        return;
    }
    (void)g_platform_guard->movable_buf_write(
        &(CarcerMovableCfg){.cell = one->cell, .offset = 0u, .src = starts->at, .bytes = bytes});
    (void)g_platform_guard->movable_buf_write(
        &(CarcerMovableCfg){.cell = one->cell, .offset = bytes, .src = starts->line, .bytes = bytes});
    s_starts.puts += 1ULL;
    one->put = s_starts.puts;
    one->stamp = stamp;
    one->count = starts->count;
    one->lines = starts->lines;
    one->size = starts->size;
    one->mixed = starts->mixed;
    one->crlf = starts->crlf;
}

void cli_pages_starts_get(const char *full, unsigned long long stamp, FilePageStarts *starts)
{
    const PagesStarts *const one = starts_at(full);
    if ((one == EMBED_NULL) || (one->stamp != stamp))
    {
        return;
    }
    const embed_word bytes = (embed_word)one->count * EMBED_SIZEOF(*starts->at);
    starts->owner = g_editor_owner;
    starts->at = g_platform_guard->temporary_buf_alloc(2u * bytes, g_editor_owner);
    if (starts->at == EMBED_NULL)
    {
        return;
    }
    starts->line = starts->at + one->count;
    starts->count = one->count;
    starts->capacity = one->count;
    starts->lines = one->lines;
    starts->size = one->size;
    starts->mixed = one->mixed;
    starts->crlf = one->crlf;
    starts->known = g_platform_guard->movable_buf_read(
        &(CarcerMovableCfg){.cell = one->cell, .offset = 0u, .dst = starts->at, .bytes = 2u * bytes});
}

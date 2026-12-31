// tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
// SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
// pages_hits.c: the lines of a block that can hold a match, by a sift of the bytes of the file.
//
// The search of a document compares UTF-16 units. To make the units of a line, the code decodes each character of it.
// Most lines hold no match, and the sift finds that in the bytes with no decode. A line that holds a match in units
// holds the bytes of the query too, because each character has one form in UTF-8. Three cases differ:
//   - a pattern, and a query without case that has a character outside ASCII. The sift does not read them.
//   - U+FFFD in the query. A byte that is not UTF-8 reads as that character too.
//   - an s or a k in a query without case. The long s and the Kelvin sign match them, and their bytes are others.
// In these cases the answer is each line
#include "pages_hits.h"

#include "base/pool/pool.h"
#include "text/json_tree/json_tree.h"
#include "text/sift.h"

#include "embed_dispatch_layout.h"

// the lines with a hit so far, and the line of the hit before
typedef struct
{
    const FilePageLines *lines;
    unsigned long long *line;
    unsigned long long count;
    unsigned long long at;
} PagesHits;

static void pages_hit_at(const EachAtCfg *args)
{
    // Explicit cast reads the context as the lines so far
    PagesHits *const hits = (PagesHits *)args->context;
    while (((hits->at + 1ULL) < hits->lines->count) && (hits->lines->start[hits->at + 1ULL] <= args->at))
    {
        hits->at += 1ULL;
    }
    if ((hits->count == 0ULL) || (hits->line[hits->count - 1ULL] != hits->at))
    {
        hits->line[hits->count] = hits->at;
        hits->count += 1ULL;
    }
}

static void pages_hit_counted(const EachAtCfg *args)
{
    (void)args;
}

// 1 where the bytes of the block hold `sequence`
static int pages_bytes_hold(const FilePageLines *lines, const char *sequence, unsigned long long length)
{
    // Explicit casts read the chars of the block and of the sequence as bytes
    return EMBED_CALL(sift_length_table.find_all, SiftLengthCfg, .text = (const unsigned char *)lines->text,
                      .length = lines->used, .needle = (const unsigned char *)sequence, .needle_length = length,
                      .fold = 0, .found = pages_hit_counted, .context = EMBED_NULL) != 0ULL;
}

unsigned long long pages_hits_find(const FilePageLines *lines, const DocNeedle *needle, unsigned long long *line)
{
    const unsigned long long size = cellul.len(&(CatenaFinitaCfg){.src = needle->query, .cap = POOL_BYTES});
    int bytes_tell = !needle->regex && (size != 0ULL);
    int others = 0;
    for (unsigned long long at = 0ULL; bytes_tell && (at < size);)
    {
        unsigned int character = 0u;
        // Explicit cast reads the chars of the query as bytes
        at += EMBED_CALL(json_tree_length.lossy_character, JsonTreeLengthCfg,
                         .text_bytes = (const unsigned char *)needle->query, .length = size, .at = at,
                         .character = &character);
        bytes_tell = (character != 0xfffdu) && (needle->match_case || (character < 0x80u));
        const unsigned int small = character | 0x20u;
        others = others || (!needle->match_case && ((small == 's') || (small == 'k')));
    }
    // the long s and the Kelvin sign in UTF-8
    if (!bytes_tell ||
        (others && (pages_bytes_hold(lines, "\xc5\xbf", 2ULL) || pages_bytes_hold(lines, "\xe2\x84\xaa", 3ULL))))
    {
        return PAGES_HITS_ALL;
    }
    PagesHits hits = {lines, line, 0ULL, 0ULL};
    (void)EMBED_CALL(sift_length_table.find_all, SiftLengthCfg, .text = (const unsigned char *)lines->text,
                     .length = lines->used, .needle = (const unsigned char *)needle->query, .needle_length = size,
                     .fold = !needle->match_case, .found = pages_hit_at, .context = &hits);
    return hits.count;
}

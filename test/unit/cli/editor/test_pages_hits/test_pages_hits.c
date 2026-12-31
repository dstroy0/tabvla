// tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
// SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
// test_pages_hits.c: the cases of one source, named below.
// The search of a block by the lines that the sift gives finds what the search of each line of it finds. The source:
// src/cli/editor/pages_hits.c
#include "src/cli/editor/cli_pages.c"
#include "src/cli/editor/pages_hits.h"
#include "test/support/cli/cli_unity.h"

#define BLOCK_LINES 40u
#define BLOCK_BYTES 4096u
#define BLOCK_MATCHES 1024u
#define BLOCK_ROUNDS 6000u

// The parts of the lines and of the queries. They have the long s, the Kelvin sign, characters of two, three and four
// bytes, U+FFFD, and bytes that are not UTF-8
static const char *const s_parts[] = {"a",
                                      "A",
                                      "b",
                                      "s",
                                      "S",
                                      "k",
                                      "K",
                                      "\xc5\xbf",
                                      "\xe2\x84\xaa",
                                      "\xc3\xa9",
                                      "_",
                                      "$",
                                      "1",
                                      " ",
                                      ".",
                                      "\xf0\x9f\x98\x80",
                                      "\xef\xbf\xbd",
                                      "\xff",
                                      "\xc3",
                                      "ab"};

// the matches of one search
typedef struct
{
    unsigned long long match[BLOCK_MATCHES][3];
    unsigned long long count;
} BlockMatches;

static BlockMatches s_each_line;
static BlockMatches s_hit_lines;
static char s_block_text[BLOCK_BYTES];
static unsigned long long s_block_start[BLOCK_LINES];
static unsigned long long s_block_length[BLOCK_LINES];
static unsigned int s_seed;

void setUp(void)
{
    cli_unity_begun();
    s_seed = 0x2545f491u;
}

void tearDown(void)
{
}

// the next number of a fixed row of numbers, below `below`
static unsigned int number_below(unsigned int below)
{
    s_seed ^= s_seed << 13u;
    s_seed ^= s_seed >> 17u;
    s_seed ^= s_seed << 5u;
    return s_seed % below;
}

static void match_kept(const Found3Cfg *args)
{
    BlockMatches *const matches = (BlockMatches *)args->context;
    if (matches->count < BLOCK_MATCHES)
    {
        matches->match[matches->count][0] = args->line;
        matches->match[matches->count][1] = args->from;
        matches->match[matches->count][2] = args->to;
    }
    matches->count += 1ULL;
}

// up to `most` parts put after the text of `line`
static void parts_put(VerbaLinea *line, unsigned int most)
{
    const unsigned int count = number_below(most + 1u);
    for (unsigned int at = 0u; at < count; at += 1u)
    {
        mmgr_line_put(line, s_parts[number_below(EMBED_SIZEOF(s_parts) / EMBED_SIZEOF(s_parts[0]))]);
    }
}

// a block of lines of parts
static FilePageLines block_made(void)
{
    FilePageLines lines = {.start = s_block_start, .length = s_block_length, .text = s_block_text};
    VerbaLinea text = {s_block_text, EMBED_SIZEOF(s_block_text), 0ULL};
    lines.count = 1ULL + number_below(BLOCK_LINES);
    for (unsigned long long at = 0ULL; at < lines.count; at += 1ULL)
    {
        s_block_start[at] = text.at;
        parts_put(&text, 12u);
        s_block_length[at] = text.at - s_block_start[at];
    }
    lines.used = text.at;
    return lines;
}

// the two searches of `lines` for `needle`, with the same answer and the same matches
static void searches_agree(const FilePageLines *lines, const DocNeedle *needle, unsigned long long max)
{
    char error_text[256];
    VerbaLinea why = {error_text, EMBED_SIZEOF(error_text), 0ULL};
    unsigned long long block_max = FILE_PAGE_BLOCK;
    s_each_line.count = 0ULL;
    s_hit_lines.count = 0ULL;
    const PagesBlockSought each_line = pages_lines_find(
        lines, &block_max,
        &(DocumentLinesCfg){
            .needle = needle, .max = max, .each = match_kept, .context = &s_each_line, .err_msg = &why});
    why.at = 0ULL;
    const PagesBlockSought hit_lines = pages_block_find(
        lines, &block_max,
        &(DocumentLinesCfg){
            .needle = needle, .max = max, .each = match_kept, .context = &s_hit_lines, .err_msg = &why});
    TEST_ASSERT_EQUAL_INT_MESSAGE((int)each_line, (int)hit_lines, needle->query);
    TEST_ASSERT_EQUAL_UINT64_MESSAGE(s_each_line.count, s_hit_lines.count, needle->query);
    TEST_ASSERT_TRUE(s_each_line.count <= BLOCK_MATCHES);
    if (s_each_line.count != 0ULL)
    {
        TEST_ASSERT_EQUAL_MEMORY_MESSAGE(s_each_line.match, s_hit_lines.match,
                                         s_each_line.count * EMBED_SIZEOF(s_each_line.match[0]), needle->query);
    }
}

void test_a_search_by_the_lines_of_the_sift_finds_what_a_search_of_each_line_finds(void)
{
    unsigned long long found = 0ULL;
    for (unsigned int round = 0u; round < BLOCK_ROUNDS; round += 1u)
    {
        const FilePageLines lines = block_made();
        char query[64];
        VerbaLinea query_line = {query, EMBED_SIZEOF(query), 0ULL};
        parts_put(&query_line, 3u);
        (void)mmgr_line_finish(&query_line);
        const DocNeedle needle = {query, number_below(8u) == 0u, (int)number_below(2u), (int)number_below(2u)};
        searches_agree(&lines, &needle, (number_below(4u) == 0u) ? 3ULL : BLOCK_MATCHES);
        found += s_each_line.count;
    }
    // a run that finds nothing tells nothing
    TEST_ASSERT_TRUE(found > BLOCK_ROUNDS);
}

void test_only_the_lines_with_a_hit_are_given(void)
{
    static char s_three[] = "onetwoone";
    unsigned long long start[3] = {0ULL, 3ULL, 6ULL};
    unsigned long long length[3] = {3ULL, 3ULL, 3ULL};
    unsigned long long line[3] = {9ULL, 9ULL, 9ULL};
    const FilePageLines lines = {.start = start, .length = length, .count = 3ULL, .text = s_three, .used = 9ULL};
    TEST_ASSERT_EQUAL_UINT64(2ULL, pages_hits_find(&lines, &(DocNeedle){"ONE", 0, 0, 0}, line));
    TEST_ASSERT_EQUAL_UINT64(0ULL, line[0]);
    TEST_ASSERT_EQUAL_UINT64(2ULL, line[1]);
    TEST_ASSERT_EQUAL_UINT64(0ULL, pages_hits_find(&lines, &(DocNeedle){"ONE", 0, 1, 0}, line));
}

void test_the_bytes_do_not_tell_the_lines_of_a_pattern_or_of_a_query_outside_them(void)
{
    static char s_long_s[] = "\xc5\xbfum";
    unsigned long long start[1] = {0ULL};
    unsigned long long length[1] = {4ULL};
    unsigned long long line[1] = {0ULL};
    const FilePageLines lines = {.start = start, .length = length, .count = 1ULL, .text = s_long_s, .used = 4ULL};
    TEST_ASSERT_EQUAL_UINT64(PAGES_HITS_ALL, pages_hits_find(&lines, &(DocNeedle){"um", 1, 1, 0}, line));
    TEST_ASSERT_EQUAL_UINT64(PAGES_HITS_ALL, pages_hits_find(&lines, &(DocNeedle){"\xc3\xa9", 0, 0, 0}, line));
    TEST_ASSERT_EQUAL_UINT64(PAGES_HITS_ALL, pages_hits_find(&lines, &(DocNeedle){"\xef\xbf\xbd", 0, 1, 0}, line));
    TEST_ASSERT_EQUAL_UINT64(PAGES_HITS_ALL, pages_hits_find(&lines, &(DocNeedle){"sum", 0, 0, 0}, line));
    TEST_ASSERT_EQUAL_UINT64(0ULL, pages_hits_find(&lines, &(DocNeedle){"sum", 0, 1, 0}, line));
}

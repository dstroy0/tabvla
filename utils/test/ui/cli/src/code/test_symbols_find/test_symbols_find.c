// tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
// SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
// test_symbols_find.c: the cases of one source, named below.
// Each function of the source gets a case that shows what it does. The source:
// ui/cli/src/code/symbols_find.c
//
// The lines that a call reads out of a file are those of the file, wherever the windows of the read end
#include "base/callback_cfg/callback_cfg.h"
#include "ui/cli/src/code/symbols_find.h"
#include "utils/test/src/ui/cli/unit/support/cli_unity.h"

#define TEXT_MAX (3u << 20u)

static char s_folder[PATH_MAX_LEN];
static char s_full[PATH_MAX_LEN];
static char s_text[TEXT_MAX];

void setUp(void)
{
    cli_unity_begun();
}

void tearDown(void)
{
}

static void written(unsigned long long size)
{
    cli_unity_folder("build/harness/symbols_find", s_folder);
    EMBED_CALL(root_internal.full, JupyterRootCtx, .root = s_folder, .relative = "lines.txt", .joined = s_full);
    TEST_ASSERT_TRUE(platform_file_written(s_full, s_text, size));
}

// the lines read are `size` bytes at `expected`
static void lines_are(unsigned int line, unsigned int lines, const char *expected, unsigned long long size)
{
    unsigned long long read = 0ULL;
    char *const text = symbols_find_lines_alloc(s_full, line, lines, &read);
    TEST_ASSERT_TRUE(text != EMBED_NULL);
    TEST_ASSERT_EQUAL_UINT64(size, read);
    TEST_ASSERT_EQUAL_INT(
        0, (size == 0ULL) ? 0 : memor.cmp(&(MemoriaCfg){.src = text, .other = expected, .bytes = (embed_word)size}));
    g_platform_guard->buf_release(text, g_code_owner);
}

static void lines_none(unsigned int line)
{
    unsigned long long read = 1ULL;
    TEST_ASSERT_TRUE(symbols_find_lines_alloc(s_full, line, 1u, &read) == EMBED_NULL);
    TEST_ASSERT_EQUAL_UINT64(0ULL, read);
}

void test_the_lines_of_a_small_file(void)
{
    VerbaLinea line = {s_text, EMBED_SIZEOF(s_text), 0ULL};
    mmgr_line_put(&line, "one\ntwo\n\nfour");
    written(line.at);
    lines_are(0u, 1u, "one\n", 4ULL);
    lines_are(1u, 2u, "two\n\n", 5ULL);
    lines_are(3u, 1u, "four", 4ULL);
    lines_are(3u, 9u, "four", 4ULL);
    lines_are(0u, 9u, "one\ntwo\n\nfour", 13ULL);
    lines_none(4u);
    lines_none(400u);
}

void test_a_file_that_is_not_there_gives_no_lines(void)
{
    written(0ULL);
    EMBED_CALL(root_internal.full, JupyterRootCtx, .root = s_folder, .relative = "none.txt", .joined = s_full);
    lines_none(0u);
}

void test_each_line_near_the_end_of_a_window_comes_whole(void)
{
    VerbaLinea line = {s_text, EMBED_SIZEOF(s_text), 0ULL};
    static unsigned long long s_start[70000];
    unsigned int lines = 0u;
    while (line.at < ((2ULL << 20u) + 4096ULL))
    {
        s_start[lines] = line.at;
        mmgr_line_put(&line, "line ");
        mmgr_line_decimal(&line, lines, 0u);
        for (unsigned int more = 0u; more < (lines % 60u); more += 1u)
        {
            mmgr_line_ch(&line, '.');
        }
        mmgr_line_ch(&line, '\n');
        lines += 1u;
    }
    s_start[lines] = line.at;
    TEST_ASSERT_TRUE(mmgr_line_ok(&line));
    written(line.at);
    unsigned int checked = 0u;
    for (unsigned int at = 0u; at < lines; at += 1u)
    {
        const unsigned long long past = s_start[at] % CLI_SYMBOL_LINES_MAX;
        const int near = (past < 200ULL) || (past > (CLI_SYMBOL_LINES_MAX - 200ULL)) || (at > (lines - 3u));
        if (near)
        {
            const unsigned int end = ((at + 2u) < lines) ? (at + 2u) : lines;
            lines_are(at, 2u, s_text + s_start[at], s_start[end] - s_start[at]);
            checked += 1u;
        }
    }
    TEST_ASSERT_GREATER_THAN_UINT(8u, checked);
    lines_none(lines + 1u);
}

void test_a_name_is_found_at_each_place_around_the_end_of_a_window(void)
{
    static const char s_name[] = "wanted";
    const unsigned long long length = EMBED_SIZEOF(s_name) - 1ULL;
    const unsigned long long size = (2ULL * CLI_SYMBOL_FIND_WINDOW) + 40ULL;
    // the name over the end of the first window and of the second, and at both ends of the file
    const unsigned long long edges[4] = {0ULL, CLI_SYMBOL_FIND_WINDOW - 8ULL, (2ULL * CLI_SYMBOL_FIND_WINDOW) - 16ULL,
                                         size - length - 9ULL};
    for (unsigned int edge = 0u; edge < 4u; edge += 1u)
    {
        for (unsigned long long place = 0ULL; place < 10ULL; place += 1ULL)
        {
            memor.set(&(MemoriaCfg){.dst = s_text, .val = 32, .bytes = (embed_word)size});
            memor.cpy(&(MemoriaCfg){.dst = s_text + edges[edge] + place, .src = s_name, .bytes = (embed_word)length});
            written(size);
            TEST_ASSERT_TRUE(symbols_find_name_in_file(s_full, s_name, length));
            // the same name without its last byte is not the name
            s_text[edges[edge] + place + length - 1ULL] = 32;
            written(size);
            TEST_ASSERT_FALSE(symbols_find_name_in_file(s_full, s_name, length));
        }
    }
}

void test_a_name_is_in_no_file_shorter_than_it_and_in_none_that_is_not_there(void)
{
    VerbaLinea line = {s_text, EMBED_SIZEOF(s_text), 0ULL};
    mmgr_line_put(&line, "want");
    written(line.at);
    TEST_ASSERT_FALSE(symbols_find_name_in_file(s_full, "wanted", 6ULL));
    TEST_ASSERT_TRUE(symbols_find_name_in_file(s_full, "want", 4ULL));
    TEST_ASSERT_FALSE(symbols_find_name_in_file(s_full, "want", 0ULL));
    EMBED_CALL(root_internal.full, JupyterRootCtx, .root = s_folder, .relative = "none.txt", .joined = s_full);
    TEST_ASSERT_FALSE(symbols_find_name_in_file(s_full, "want", 4ULL));
}

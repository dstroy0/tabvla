// tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
// SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
// test_symbols_parts.c: the cases of one source, named below.
// Each function of the source gets a case that shows what it does. The source:
// ui/cli/src/code/symbols_parts.c
//
// The leaves of the parts, one part after another, are those of the whole text. No part ends inside a function
#include "base/callback_cfg/callback_cfg.h"
#include "includes/develop/code/symbols.h"
#include "ui/cli/src/code/symbols_effect_walk.h"
#include "ui/cli/src/code/symbols_parts.h"
#include "utils/test/src/ui/cli/unit/support/cli_unity.h"

#define TEXT_MAX (6u << 20u)

static char s_folder[PATH_MAX_LEN];
static char s_full[PATH_MAX_LEN];
static char s_text[TEXT_MAX];
static VerbaLinea s_line;
static CliLeafParts s_parts;

void setUp(void)
{
    cli_unity_begun();
    s_line = (VerbaLinea){s_text, EMBED_SIZEOF(s_text), 0ULL};
}

void tearDown(void)
{
}

static void written(void)
{
    cli_unity_folder("build/harness/symbols_parts", s_folder);
    EMBED_CALL(root_internal.full, JupyterRootCtx, .root = s_folder, .relative = "long.c", .joined = s_full);
    TEST_ASSERT_TRUE(platform_file_written(s_full, s_text, s_line.at));
}

// functions put after the text until it has `size` bytes, some with a condition that opens the same region twice
static void functions_put(unsigned long long size)
{
    for (unsigned int at = 0u; s_line.at < size; at += 1u)
    {
        mmgr_line_put(&s_line, "/* the function */\nstatic int\nmade_");
        mmgr_line_decimal(&s_line, at, 1u);
        mmgr_line_put(&s_line, "(int one,\n    int two)\n{\n    const char *text = \"a { b\";\n");
        if ((at % 7u) == 0u)
        {
            mmgr_line_put(&s_line,
                          "#if ONE\n    if (one) {\n#else\n    if (two) {\n#endif\n        one += 1;\n    }\n");
        }
        if ((at % 5u) == 0u)
        {
            mmgr_line_put(&s_line, "\n    /* two\r\n lines } */\r\n    one += '}';\n");
        }
        mmgr_line_put(&s_line, "    return one + two + (text != 0);\n}\n");
        if ((at % 11u) == 0u)
        {
            mmgr_line_put(&s_line,
                          "#define TWICE(n) do { \\\n    (n) += (n); \\\n} while (0)\nstruct made { int n; };\n");
        }
    }
}

// The parts of the text read against its leaves read whole, from `source` or else from the file. How many parts came
static unsigned int parts_are_whole(const char *source)
{
    CliLeafRead whole;
    TEST_ASSERT_TRUE(EMBED_CALL(cli_symbols_path_internal.leaves_save, CliSymbolsPathCtx, .path = "long.c",
                                .state = "root", .text = s_text, .size = s_line.at, .read = &whole));
    TEST_ASSERT_TRUE(
        cli_leaf_parts_begin(&s_parts, "long.c", s_full, source, (source != EMBED_NULL) ? s_line.at : 0ULL));
    unsigned int leaves = 0u;
    unsigned int parts = 0u;
    int alike = 1;
    while (cli_leaf_parts_next(&s_parts))
    {
        const CliLeafRead *const read = &s_parts.read;
        TEST_ASSERT_EQUAL_UINT(leaves, read->passed);
        TEST_ASSERT_EQUAL_UINT(parts, read->part);
        TEST_ASSERT_TRUE((leaves + read->count) <= whole.count);
        for (unsigned int at = 0u; at < read->count; at += 1u)
        {
            const CliLeaf *const one = &read->leaf[at];
            const CliLeaf *const same = &whole.leaf[leaves + at];
            const unsigned long long length = one->to - one->from;
            alike = alike && (one->line == same->line) && (one->is == same->is) && (one->does == same->does) &&
                    (length == (same->to - same->from)) &&
                    ((length == 0ULL) || (memor.cmp(&(MemoriaCfg){.src = read->text + one->from,
                                                                  .other = whole.text + same->from,
                                                                  .bytes = (embed_word)length}) == 0));
        }
        TEST_ASSERT_TRUE(alike);
        leaves += read->count;
        parts += 1u;
    }
    TEST_ASSERT_FALSE(s_parts.refused);
    TEST_ASSERT_EQUAL_UINT(whole.count, leaves);
    cli_leaf_parts_end(&s_parts);
    g_platform_guard->buf_release(whole.leaf, g_leaves_owner);
    return parts;
}

void test_the_parts_of_a_text_are_its_leaves_whole(void)
{
    // the whole read holds the leaves of a text of this size
    functions_put(900000ULL);
    written();
    TEST_ASSERT_TRUE(parts_are_whole(EMBED_NULL) >= 3u);
    TEST_ASSERT_TRUE(parts_are_whole(s_text) >= 3u);
}

void test_a_text_that_ends_in_a_line_with_no_line_end_comes_whole(void)
{
    functions_put(CLI_PARTS_BATCH - 200ULL);
    mmgr_line_put(&s_line, "int last");
    written();
    TEST_ASSERT_TRUE(parts_are_whole(EMBED_NULL) >= 1u);
    TEST_ASSERT_TRUE(parts_are_whole(s_text) >= 1u);
}

void test_a_line_longer_than_a_batch_comes_whole(void)
{
    functions_put(1000ULL);
    mmgr_line_put(&s_line, "/*");
    while (s_line.at < (5ULL * CLI_PARTS_BATCH))
    {
        mmgr_line_put(&s_line, " a long line of a comment");
    }
    mmgr_line_put(&s_line, "*/\n");
    functions_put(6ULL * CLI_PARTS_BATCH);
    written();
    TEST_ASSERT_TRUE(parts_are_whole(EMBED_NULL) >= 2u);
}

void test_each_function_is_whole_in_its_part(void)
{
    functions_put(3ULL << 20u);
    written();
    TEST_ASSERT_TRUE(cli_leaf_parts_begin(&s_parts, "long.c", s_full, EMBED_NULL, 0ULL));
    unsigned int parts = 0u;
    while (cli_leaf_parts_next(&s_parts))
    {
        const CliLeafRead *const read = &s_parts.read;
        const char *const ends = read->text + read->leaf[read->count - 1u].to;
        // the last leaf that is no blank and no comment closes a function, or ends a statement or a directive
        unsigned int last = read->count - 1u;
        while ((last != 0u) && ((read->leaf[last].is & (CLI_LEAF_BLANK | CLI_LEAF_COMMENT)) != 0u))
        {
            last -= 1u;
        }
        const char closes = read->text[read->leaf[last].to - 1ULL];
        TEST_ASSERT_TRUE((closes == '}') || (closes == ';') || (closes == ')'));
        parts += 1u;
    }
    TEST_ASSERT_FALSE(s_parts.refused);
    TEST_ASSERT_TRUE(parts >= 10u);
    cli_leaf_parts_end(&s_parts);
}

void test_a_table_longer_than_a_part_ends_a_part_between_two_of_its_lines(void)
{
    mmgr_line_put(&s_line, "static const int s_table[] = {\n");
    while (s_line.at < (5ULL << 20u))
    {
        mmgr_line_put(&s_line, "    1, 2, 3, 4, 5, 6, 7, 8,\n");
    }
    mmgr_line_put(&s_line, "};\nint after(int one)\n{\n    return one;\n}\n");
    written();
    TEST_ASSERT_TRUE(cli_leaf_parts_begin(&s_parts, "long.c", s_full, EMBED_NULL, 0ULL));
    unsigned int most = 0u;
    unsigned int last = 0u;
    while (cli_leaf_parts_next(&s_parts))
    {
        most = (s_parts.read.count > most) ? s_parts.read.count : most;
        last = s_parts.read.leaf[s_parts.read.count - 1u].line;
    }
    TEST_ASSERT_FALSE(s_parts.refused);
    TEST_ASSERT_TRUE(most < (1u << 19u));
    // the lines of the file, with the last brace on the last one
    unsigned int lines = 0u;
    for (unsigned long long at = 0ULL; at < s_line.at; at += 1ULL)
    {
        lines += (s_text[at] == '\n') ? 1u : 0u;
    }
    TEST_ASSERT_EQUAL_UINT(lines - 1u, last);
    cli_leaf_parts_end(&s_parts);
}

void test_a_text_that_does_not_read_or_has_a_line_with_no_room_is_refused(void)
{
    written();
    EMBED_CALL(root_internal.full, JupyterRootCtx, .root = s_folder, .relative = "none.c", .joined = s_full);
    TEST_ASSERT_TRUE(cli_leaf_parts_begin(&s_parts, "none.c", s_full, EMBED_NULL, 0ULL));
    TEST_ASSERT_FALSE(cli_leaf_parts_next(&s_parts));
    TEST_ASSERT_TRUE(s_parts.refused);
    cli_leaf_parts_end(&s_parts);
    // more leaves inside one function than a part holds
    mmgr_line_put(&s_line, "int long_one(void)\n{\n    int n = 0;\n");
    while (s_line.at < (3ULL << 20u))
    {
        mmgr_line_put(&s_line, "n+=1;n+=2;n+=3;\n");
    }
    mmgr_line_put(&s_line, "    return n;\n}\n");
    TEST_ASSERT_TRUE(cli_leaf_parts_begin(&s_parts, "long.c", s_full, s_text, s_line.at));
    TEST_ASSERT_FALSE(cli_leaf_parts_next(&s_parts));
    TEST_ASSERT_TRUE(s_parts.refused);
    cli_leaf_parts_end(&s_parts);
}

void test_a_line_longer_than_the_colorer_reads_marks_the_part(void)
{
    mmgr_line_put(&s_line, "int one[] = {");
    while (s_line.at < (2ULL << 20u))
    {
        mmgr_line_put(&s_line, "1,2,3,4,");
    }
    mmgr_line_put(&s_line, "0};\nint two;\n");
    TEST_ASSERT_TRUE(cli_leaf_parts_begin(&s_parts, "long.c", s_full, s_text, s_line.at));
    while (cli_leaf_parts_next(&s_parts))
    {
    }
    TEST_ASSERT_TRUE(s_parts.refused || s_parts.read.cut);
    cli_leaf_parts_end(&s_parts);
}

void test_a_long_text_alone_comes_in_parts(void)
{
    mmgr_line_put(&s_line, "int one;\n");
    written();
    TEST_ASSERT_FALSE(cli_leaf_parts_wanted(s_full, 0ULL));
    TEST_ASSERT_FALSE(cli_leaf_parts_wanted(s_full, CLI_SYMBOLS_LARGEST));
    TEST_ASSERT_TRUE(cli_leaf_parts_wanted(s_full, CLI_SYMBOLS_LARGEST + 1ULL));
    functions_put(CLI_SYMBOLS_LARGEST + 1ULL);
    written();
    TEST_ASSERT_TRUE(cli_leaf_parts_wanted(s_full, 0ULL));
}

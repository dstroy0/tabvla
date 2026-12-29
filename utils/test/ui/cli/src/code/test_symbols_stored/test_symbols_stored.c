// tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
// SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
// test_symbols_stored.c: the cases of one source, named below.
// Each function of the source gets a case that shows what it does. The source:
// ui/cli/src/code/symbols_stored.c
//
// A walked tree gives a reader the leaves that the grammar gives, and gives none for any other text
#include "base/callback_cfg/callback_cfg.h"
#include "includes/develop/code/symbols.h"
#include "ui/cli/src/code/symbols_internal.h"
#include "ui/cli/src/code/symbols_stored.h"
#include "ui/cli/src/code/symbols_tree.h"
#include "ui/cli/src/plugins/plugins_generation.h"
#include "utils/test/src/ui/cli/unit/support/cli_unity.h"

#define TEXT_MAX (1u << 20u)

typedef struct
{
    const char *path;
    const char *text;
    unsigned long long size;
} StoredText;

#define TEXT_OF(path_, text_) {path_, text_, EMBED_SIZEOF(text_) - 1ULL}

static char s_tree[PATH_MAX_LEN];
static char s_long[TEXT_MAX];

static const StoredText s_texts[] = {
    TEXT_OF("one.c", "// one\nint one(int two)\n{\n    return two * 0x1f;\n}\n"),
    TEXT_OF("open.c", "int a = 1;\n\n\n/* two\nlines */ int b"),
    TEXT_OF("windows.c", "int a;\r\n\r\nint b = 2;\r\n"),
    TEXT_OF("bytes.c", "int a; // \xff\xfe caf\xc3\xa9 \xf0\x9f\x98\x80 end\nint b;\n"),
    TEXT_OF("zero.c", "int a;\0 int b;\nint c;\n"),
    TEXT_OF("empty.c", ""),
    TEXT_OF("ends.c", "\n\n\n"),
    TEXT_OF("snake.py", "def one(two):\n    \"\"\"three\n    four\"\"\"\n    return two\n"),
    TEXT_OF("box.rs", "fn one(two: u32) -> u32 {\n    two + 1\n}\n"),
};
#define TEXTS ((unsigned int)(EMBED_SIZEOF(s_texts) / EMBED_SIZEOF(s_texts[0])))

void setUp(void)
{
    cli_unity_begun();
}

void tearDown(void)
{
}

static void written(const char *path, const char *text, unsigned long long size)
{
    char full[PATH_MAX_LEN];
    EMBED_CALL(root_internal.full, JupyterRootCtx, .root = s_tree, .relative = path, .joined = full);
    TEST_ASSERT_TRUE(platform_file_written(full, text, size));
}

static void walked(void)
{
    tree_forgotten();
    EMBED_CALL(symbols_root.tree_walk, SymbolsRootCfg, .root = s_tree);
    TEST_ASSERT_FALSE(tree_unwalked_within(20000ULL));
}

// 1 where the branch at `path` gives leaves for the text. The case fails where they are not those of the grammar
static int stored_right(const char *path, const char *text, unsigned long long size)
{
    CliLeafRead stored;
    if (!EMBED_CALL(cli_leaves_stored, CliLeavesStoredCtx, .path = path, .text = text, .size = size, .read = &stored))
    {
        return 0;
    }
    CliLeafNames names;
    CliLeafRead colored = {.text = text, .size = size, .names = &names};
    TEST_ASSERT_TRUE(EMBED_CALL(cli_symbols_leaves_in, CliSymbolsPathReadLanguagesTextCtx, .path = path,
                                .state = "root", .text = text, .size = size,
                                .each_leaves_each = cli_symbols_leaves_line, .context = &colored));
    TEST_ASSERT_FALSE(colored.refused);
    TEST_ASSERT_EQUAL_UINT_MESSAGE(colored.count, stored.count, path);
    TEST_ASSERT_EQUAL_UINT_MESSAGE(colored.lines, stored.lines, path);
    TEST_ASSERT_EQUAL_PTR(text, stored.text);
    TEST_ASSERT_EQUAL_UINT64(size, stored.size);
    for (unsigned int at = 0u; at < colored.count; at += 1u)
    {
        const CliLeaf *const one = &colored.leaf[at];
        const CliLeaf *const other = &stored.leaf[at];
        TEST_ASSERT_EQUAL_UINT64_MESSAGE(one->from, other->from, path);
        TEST_ASSERT_EQUAL_UINT64_MESSAGE(one->to, other->to, path);
        TEST_ASSERT_EQUAL_UINT64_MESSAGE(one->is, other->is, path);
        TEST_ASSERT_EQUAL_UINT_MESSAGE(one->line, other->line, path);
        TEST_ASSERT_EQUAL_UINT_MESSAGE(one->binds, other->binds, path);
        TEST_ASSERT_EQUAL_UINT_MESSAGE(one->base, other->base, path);
        TEST_ASSERT_EQUAL_UINT_MESSAGE(one->does, other->does, path);
    }
    g_platform_guard->buf_release(colored.leaf, g_leaves_owner);
    g_platform_guard->buf_release(stored.leaf, g_leaves_owner);
    return 1;
}

void test_a_branch_gives_the_leaves_that_the_grammar_gives(void)
{
    cli_unity_folder("build/harness/symbols_stored", s_tree);
    for (unsigned int at = 0u; at < TEXTS; at += 1u)
    {
        written(s_texts[at].path, s_texts[at].text, s_texts[at].size);
    }
    walked();
    for (unsigned int at = 0u; at < TEXTS; at += 1u)
    {
        // an empty text has no leaves to keep
        TEST_ASSERT_EQUAL_INT_MESSAGE(s_texts[at].size != 0ULL,
                                      stored_right(s_texts[at].path, s_texts[at].text, s_texts[at].size),
                                      s_texts[at].path);
    }
}

void test_a_leaf_of_any_length_comes_back_whole(void)
{
    static const unsigned long long lengths[] = {126ULL, 127ULL, 128ULL, 129ULL, 16383ULL, 16384ULL, 700000ULL};
    cli_unity_folder("build/harness/symbols_stored_long", s_tree);
    for (unsigned int at = 0u; at < (EMBED_SIZEOF(lengths) / EMBED_SIZEOF(lengths[0])); at += 1u)
    {
        memor.set(&(MemoriaCfg){.dst = s_long, .val = 0x78, .bytes = lengths[at]});
        memor.cpy(&(MemoriaCfg){.dst = s_long + lengths[at], .src = " = 1;\n", .bytes = 6u});
        written("long.c", s_long, lengths[at] + 6ULL);
        walked();
        TEST_ASSERT_TRUE(stored_right("long.c", s_long, lengths[at] + 6ULL));
    }
}

void test_a_text_that_differs_in_any_one_byte_gets_no_leaves(void)
{
    const StoredText *const one = &s_texts[0];
    cli_unity_folder("build/harness/symbols_stored_other", s_tree);
    written(one->path, one->text, one->size);
    walked();
    TEST_ASSERT_TRUE(stored_right(one->path, one->text, one->size));
    for (unsigned long long at = 0ULL; at < one->size; at += 1ULL)
    {
        memor.cpy(&(MemoriaCfg){.dst = s_long, .src = one->text, .bytes = one->size});
        s_long[at] = (char)(s_long[at] ^ 0x80);
        TEST_ASSERT_FALSE(stored_right(one->path, s_long, one->size));
        // the same bit of the word after it changed too
        const unsigned long long next = at + 8ULL;
        if (next < one->size)
        {
            s_long[next] = (char)(s_long[next] ^ 0x80);
            TEST_ASSERT_FALSE(stored_right(one->path, s_long, one->size));
        }
    }
    TEST_ASSERT_FALSE(stored_right(one->path, one->text, one->size - 1ULL));
    TEST_ASSERT_FALSE(stored_right("none.c", one->text, one->size));
}

void test_a_saved_file_has_the_leaves_of_its_new_text(void)
{
    static const char s_after[] = "// two\nchar *three = \"four\";\n";
    static const char *const s_changed[1] = {"one.c"};
    const StoredText *const one = &s_texts[0];
    cli_unity_folder("build/harness/symbols_stored_saved", s_tree);
    written(one->path, one->text, one->size);
    walked();
    written(one->path, s_after, EMBED_SIZEOF(s_after) - 1ULL);
    EMBED_CALL(symbols_root.tree_branches_walk, SymbolsRootCfg, .root = s_tree, .paths = s_changed, .count = 1u);
    TEST_ASSERT_TRUE(stored_right(one->path, s_after, EMBED_SIZEOF(s_after) - 1ULL));
    TEST_ASSERT_FALSE(stored_right(one->path, one->text, one->size));
}

void test_a_change_of_the_languages_lets_the_old_leaves_go_unread(void)
{
    static const char *const s_changed[1] = {"one.c"};
    const StoredText *const one = &s_texts[0];
    cli_unity_folder("build/harness/symbols_stored_languages", s_tree);
    written(one->path, one->text, one->size);
    walked();
    TEST_ASSERT_TRUE(stored_right(one->path, one->text, one->size));
    const unsigned int before = cli_languages_generation();
    plugins_languages_changed();
    TEST_ASSERT_NOT_EQUAL_UINT(before, cli_languages_generation());
    TEST_ASSERT_FALSE(stored_right(one->path, one->text, one->size));
    CliLeafRead read;
    TEST_ASSERT_TRUE(EMBED_CALL(cli_symbols_leaves_save, CliSymbolsPathCtx, .path = one->path, .state = "root",
                                .text = one->text, .size = one->size, .read = &read));
    TEST_ASSERT_GREATER_THAN_UINT(0u, read.count);
    g_platform_guard->buf_release(read.leaf, g_leaves_owner);
    EMBED_CALL(symbols_root.tree_branches_walk, SymbolsRootCfg, .root = s_tree, .paths = s_changed, .count = 1u);
    TEST_ASSERT_TRUE(stored_right(one->path, one->text, one->size));
}

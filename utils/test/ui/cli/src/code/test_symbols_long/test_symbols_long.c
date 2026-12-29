// tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
// SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
// test_symbols_long.c: the cases of one source, named below.
// Each function of the source gets a case that shows what it does. The source:
// ui/cli/src/code/symbols_long.c
//
// A file past the largest that a walk reads whole gets the declarations that one read of its whole text gives
#include "base/callback_cfg/callback_cfg.h"
#include "includes/develop/code/symbols.h"
#include "ui/cli/src/code/symbols_effect_walk.h"
#include "ui/cli/src/code/symbols_long.h"
#include "utils/test/src/ui/cli/unit/support/cli_unity.h"

#define TEXT_MAX (6u << 20u)

static char s_tree[PATH_MAX_LEN];
static char s_text[TEXT_MAX];

// the names passed on: how many, and a hash of their bytes in order
typedef struct
{
    unsigned int count;
    unsigned long long hash;
} Names;

// the declaration that a query found: how many, and the line of the last
typedef struct
{
    unsigned int count;
    unsigned int line;
} Found;

void setUp(void)
{
    cli_unity_begun();
}

void tearDown(void)
{
}

static void name_added(Names *names, const char *text, unsigned long long length)
{
    for (unsigned long long at = 0ULL; at < length; at += 1ULL)
    {
        names->hash = (names->hash ^ (unsigned char)text[at]) * 0x100000001b3ULL;
    }
    names->hash = (names->hash ^ 0x100ULL) * 0x100000001b3ULL;
    names->count += 1u;
}

static void name_declared(const DeclaredCfg *args)
{
    name_added((Names *)args->context, args->name, args->length);
}

static void name_stored(const EachTextLengthCfg *args)
{
    name_added((Names *)args->context, args->text, args->length);
}

static void declaration_found(const EachFoundCfg *args)
{
    Found *const found = (Found *)args->context;
    found->count += 1u;
    found->line = args->line;
}

static Names names_stored(const char *path)
{
    Names names = {0u, 0ULL};
    (void)EMBED_CALL(symbols_path_each.names_each, SymbolsPathEachCfg, .path = path, .each = name_stored,
                     .context = &names);
    return names;
}

static Names names_whole(const char *path, unsigned long long size)
{
    Names names = {0u, 0ULL};
    EMBED_CALL(symbols_path_text_size.declare, SymbolsPathTextSizeCfg, .path = path, .text = s_text, .size = size,
               .each_declared = name_declared, .context = &names);
    return names;
}

static void long_waited(void)
{
    Wake pause = WAKE_INIT;
    const unsigned long long last_ms = clock_milliseconds() + 60000ULL;
    while (cli_long_going() && (clock_milliseconds() < last_ms))
    {
        (void)EMBED_CALL(wake_internal.wake_wait_for, WakeCtx, .wake = &pause, .milliseconds_u64 = 5ULL);
    }
    TEST_ASSERT_FALSE_MESSAGE(cli_long_going(), "the worker walked the long file");
}

static void written(const char *path, unsigned long long size)
{
    char full[PATH_MAX_LEN];
    EMBED_CALL(root_internal.full, JupyterRootCtx, .root = s_tree, .relative = path, .joined = full);
    TEST_ASSERT_TRUE(platform_file_written(full, s_text, size));
}

static void walked(void)
{
    tree_forgotten();
    EMBED_CALL(symbols_root.tree_walk, SymbolsRootCfg, .root = s_tree);
    TEST_ASSERT_FALSE(tree_unwalked_within(20000ULL));
    long_waited();
}

// Functions with comments of many lines between them, `bytes` of text at least. Most of the text is comment. Thus the
// windows end in one, and a window that lost the state of the grammar would declare the names in it
static void functions_put(VerbaLinea *line, unsigned int *next, unsigned long long bytes)
{
    const unsigned long long until = line->at + bytes;
    while (line->at < until)
    {
        for (unsigned int one = 0u; one < 4u; one += 1u)
        {
            mmgr_line_put(line, "int walked_");
            mmgr_line_decimal(line, *next, 6u);
            mmgr_line_put(line, "(int n)\n{\n    return n;\n}\n");
            *next += 1u;
        }
        mmgr_line_put(line, "/*\n");
        for (unsigned int one = 0u; one < 60u; one += 1u)
        {
            mmgr_line_put(line, "int hidden(int n) { return n; }\n");
        }
        mmgr_line_put(line, "*/\n");
    }
}

static void tree_made(const char *folder)
{
    cli_unity_folder(folder, s_tree);
    const char *const init[2] = {"init", "-q"};
    cli_unity_git(s_tree, init, 2u);
}

void test_a_long_file_has_the_declarations_of_one_read_of_its_whole_text(void)
{
    tree_made("build/harness/symbols_long");
    VerbaLinea line = {s_text, EMBED_SIZEOF(s_text), 0ULL};
    unsigned int next = 0u;
    functions_put(&line, &next, 5ULL << 20u);
    mmgr_line_put(&line, "int last_of_the_file;");
    const unsigned long long size = line.at;
    TEST_ASSERT_TRUE(mmgr_line_ok(&line));
    written("long.c", size);
    walked();
    const Names whole = names_whole("long.c", size);
    const Names stored = names_stored("long.c");
    TEST_ASSERT_EQUAL_UINT(next + 1u, whole.count);
    TEST_ASSERT_EQUAL_UINT(whole.count, stored.count);
    TEST_ASSERT_EQUAL_UINT64(whole.hash, stored.hash);
    unsigned int lines = 0u;
    for (unsigned long long at = 0ULL; at < size; at += 1ULL)
    {
        lines += (s_text[at] == '\n') ? 1u : 0u;
    }
    Found found = {0u, 0u};
    (void)EMBED_CALL(symbols_query_max.tree_declarations_each, SymbolsQueryMaxCfg, .query = "last_of_the_file",
                     .max = 1u, .each = declaration_found, .context = &found);
    TEST_ASSERT_EQUAL_UINT(1u, found.count);
    TEST_ASSERT_EQUAL_UINT(lines, found.line);
    tree_forgotten();
}

void test_a_line_longer_than_a_window_hides_no_name_after_it(void)
{
    tree_made("build/harness/symbols_long_line");
    VerbaLinea line = {s_text, EMBED_SIZEOF(s_text), 0ULL};
    mmgr_line_put(&line, "int before;\nint wide[] = {");
    for (unsigned int at = 0u; at < (5u << 18u); at += 1u)
    {
        mmgr_line_put(&line, "1, ");
    }
    mmgr_line_put(&line, "1};\nint after;\n");
    TEST_ASSERT_TRUE(mmgr_line_ok(&line));
    TEST_ASSERT_GREATER_THAN_UINT64(3ULL * CLI_SYMBOLS_LARGEST, line.at);
    written("wide.c", line.at);
    walked();
    Names expected = {0u, 0ULL};
    name_added(&expected, "before", 6ULL);
    name_added(&expected, "after", 5ULL);
    const Names stored = names_stored("wide.c");
    TEST_ASSERT_EQUAL_UINT(expected.count, stored.count);
    TEST_ASSERT_EQUAL_UINT64(expected.hash, stored.hash);
    Found found = {0u, 0u};
    (void)EMBED_CALL(symbols_query_max.tree_declarations_each, SymbolsQueryMaxCfg, .query = "after", .max = 1u,
                     .each = declaration_found, .context = &found);
    TEST_ASSERT_EQUAL_UINT(2u, found.line);
    tree_forgotten();
}

void test_a_save_in_the_middle_of_a_walk_leaves_the_names_of_the_new_file(void)
{
    static const char *const s_saved[1] = {"saved.c"};
    tree_made("build/harness/symbols_long_saved");
    unsigned int next = 0u;
    VerbaLinea line = {s_text, EMBED_SIZEOF(s_text), 0ULL};
    functions_put(&line, &next, 5ULL << 20u);
    written("saved.c", line.at);
    tree_forgotten();
    EMBED_CALL(symbols_root.tree_walk, SymbolsRootCfg, .root = s_tree);
    TEST_ASSERT_FALSE(tree_unwalked_within(20000ULL));
    TEST_ASSERT_TRUE_MESSAGE(cli_long_going(), "the walk of the tree does not wait for the long file");
    line = (VerbaLinea){s_text, EMBED_SIZEOF(s_text), 0ULL};
    next = 500000u;
    functions_put(&line, &next, 2ULL << 20u);
    written("saved.c", line.at);
    EMBED_CALL(symbols_root.tree_branches_walk, SymbolsRootCfg, .root = s_tree, .paths = s_saved, .count = 1u);
    long_waited();
    const Names whole = names_whole("saved.c", line.at);
    const Names stored = names_stored("saved.c");
    TEST_ASSERT_EQUAL_UINT(whole.count, stored.count);
    TEST_ASSERT_EQUAL_UINT64(whole.hash, stored.hash);
    tree_forgotten();
}

void test_a_folder_let_go_ends_the_walk_of_its_long_file(void)
{
    tree_made("build/harness/symbols_long_let_go");
    unsigned int next = 0u;
    VerbaLinea line = {s_text, EMBED_SIZEOF(s_text), 0ULL};
    functions_put(&line, &next, 5ULL << 20u);
    written("gone.c", line.at);
    tree_forgotten();
    EMBED_CALL(symbols_root.tree_walk, SymbolsRootCfg, .root = s_tree);
    TEST_ASSERT_FALSE(tree_unwalked_within(20000ULL));
    tree_forgotten();
    long_waited();
    TEST_ASSERT_EQUAL_UINT(0u, names_stored("gone.c").count);
}

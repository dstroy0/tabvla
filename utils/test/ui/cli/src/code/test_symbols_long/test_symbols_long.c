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
#include "ui/cli/src/code/symbols_branch.h"
#include "ui/cli/src/code/symbols_long.h"
#include "ui/cli/src/code/symbols_parts.h"
#include "ui/cli/src/editor/pages.h"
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

// 1 where functions_put puts no comment, as in most code. Each part of such a text starts in the state `root`
static int s_code;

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
        if (s_code)
        {
            continue;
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

void test_a_part_that_starts_in_a_comment_has_the_right_names_and_costs_no_second_walk(void)
{
    tree_made("build/harness/symbols_long_comments");
    VerbaLinea line = {s_text, EMBED_SIZEOF(s_text), 0ULL};
    unsigned int next = 0u;
    functions_put(&line, &next, 5ULL << 20u);
    const unsigned long long size = line.at;
    TEST_ASSERT_TRUE(mmgr_line_ok(&line));
    written("comments.c", size);
    const unsigned long long before = cli_long_bytes();
    walked();
    const unsigned long long colored = cli_long_bytes() - before;
    const Names whole = names_whole("comments.c", size);
    const Names stored = names_stored("comments.c");
    TEST_ASSERT_EQUAL_UINT(next, whole.count);
    TEST_ASSERT_EQUAL_UINT(whole.count, stored.count);
    TEST_ASSERT_EQUAL_UINT64(whole.hash, stored.hash);
    // the lanes guess the state of a part, and the parts after a wrong guess get their color again
    TEST_ASSERT_GREATER_OR_EQUAL_UINT64(size, colored);
    TEST_ASSERT_LESS_THAN_UINT64(2ULL * size, colored);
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

// the declarations of a branch or of a walk of a text: how many, and a hash of their names, types and lines in order
typedef struct
{
    const char *path;
    unsigned int count;
    unsigned long long hash;
    unsigned long long written;
    int awaits;
} Branched;

static void declaration_added(Branched *declared, const char *name, unsigned long long length, const char *type,
                              unsigned int line)
{
    Names one = {0u, declared->hash};
    name_added(&one, name, length);
    name_added(&one, type, cellul.len(&(CatenaFinitaCfg){.src = type, .cap = NAME_MAX_LEN}));
    declared->hash = (one.hash ^ line) * 0x100000001b3ULL;
    declared->count += 1u;
}

static void declaration_walked(const DeclaredCfg *args)
{
    declaration_added((Branched *)args->context, args->name, args->length, args->type, args->line);
}

static void branch_declared_job(void *context)
{
    Branched *const declared = (Branched *)context;
    const unsigned int file =
        EMBED_CALL(cli_symbols_tree_path.branch_get, CliSymbolsTreePathCfg, .path = declared->path);
    if (file == BRANCHES_MAX)
    {
        return;
    }
    CliTreeBranch branch;
    EMBED_CALL(cli_symbols_tree_at.branch_read, CliSymbolsTreeAtCfg, .file = file, .branch_out = &branch);
    declared->written = branch.written;
    declared->awaits = branch.awaits;
    char *const copy = g_platform_guard->temporary_buf_alloc(branch.bytes, g_code_owner);
    if ((copy == EMBED_NULL) || !g_platform_guard->movable_buf_read(&(CarcerMovableCfg){
                                    .cell = branch.cell, .offset = 0u, .dst = copy, .bytes = branch.bytes}))
    {
        return;
    }
    const CliDeclaration *const each =
        EMBED_CALL(cli_symbols_tree_branch_scratch.branch_copy_declarations, CliSymbolsTreeBranchScratchCfg,
                   .branch = &branch, .scratch_read = copy);
    for (unsigned int at = 0u; at < branch.count; at += 1u)
    {
        declaration_added(declared, copy + each[at].name, each[at].length, copy + each[at].type, each[at].line);
    }
    g_platform_guard->buf_release(copy, g_code_owner);
}

static Branched branch_declared(const char *path)
{
    Branched declared = {.path = path};
    cli_tree_run(branch_declared_job, &declared);
    return declared;
}

// the branch at `path` has the names, types and lines of one walk over the whole text in s_text
static void branch_is_whole(const char *path, unsigned long long size, const char *step)
{
    long_waited();
    Branched whole = {.path = path};
    EMBED_CALL(symbols_path_text_size.declare, SymbolsPathTextSizeCfg, .path = path, .text = s_text, .size = size,
               .each_declared = declaration_walked, .context = &whole);
    const Branched branch = branch_declared(path);
    TEST_ASSERT_GREATER_THAN_UINT_MESSAGE(100u, whole.count, step);
    TEST_ASSERT_EQUAL_UINT_MESSAGE(whole.count, branch.count, step);
    TEST_ASSERT_EQUAL_UINT64_MESSAGE(whole.hash, branch.hash, step);
}

// The text open in a view, and s_text as the text it must have
typedef struct
{
    const char *key;
    char full[PATH_MAX_LEN];
    unsigned long long size;
    unsigned int random;
} Opened;

static unsigned int next_random(Opened *opened, unsigned int below)
{
    opened->random ^= opened->random << 13u;
    opened->random ^= opened->random >> 17u;
    opened->random ^= opened->random << 5u;
    return opened->random % below;
}

static void text_opened(Opened *opened, const char *path)
{
    char out_text[256];
    char why[ERR_MSG_MAX_LEN];
    VerbaLinea out = {out_text, EMBED_SIZEOF(out_text), 0ULL};
    VerbaLinea err_msg = {why, EMBED_SIZEOF(why), 0ULL};
    EMBED_CALL(root_internal.full, JupyterRootCtx, .root = s_tree, .relative = path, .joined = opened->full);
    TEST_ASSERT_TRUE(EMBED_CALL(cli_pages_path.open, CliPagesPathCfg, .key = opened->key, .path = opened->full,
                                .out = &out, .err_msg = &err_msg));
    unsigned long long lines = 0ULL;
    TEST_ASSERT_TRUE(EMBED_CALL(cli_pages.whole, CliPagesCfg, .key = opened->key, .lines = &lines));
}

static unsigned long long line_start(const Opened *opened, unsigned long long line)
{
    unsigned long long at = 0ULL;
    for (unsigned long long passed = 0ULL; (passed < line) && (at < opened->size); at += 1ULL)
    {
        passed += (s_text[at] == '\n') ? 1ULL : 0ULL;
    }
    return at;
}

static unsigned int text_lines(const Opened *opened)
{
    unsigned int lines = 1u;
    for (unsigned long long at = 0ULL; at < opened->size; at += 1ULL)
    {
        lines += (s_text[at] == '\n') ? 1u : 0u;
    }
    return lines;
}

// `text` put over the lines from `from` to the start of the line `to`, in the open text and in s_text
static void text_edited(Opened *opened, unsigned long long from, unsigned long long to, const char *text,
                        unsigned long long length)
{
    char out_text[256];
    char why[ERR_MSG_MAX_LEN];
    VerbaLinea out = {out_text, EMBED_SIZEOF(out_text), 0ULL};
    VerbaLinea err_msg = {why, EMBED_SIZEOF(why), 0ULL};
    const Edit edit = {.from = {from, 0ULL}, .to = {to, 0ULL}, .text = text, .length = length};
    const Edit *const change = &edit;
    const unsigned int one = 1u;
    TEST_ASSERT_TRUE_MESSAGE(EMBED_CALL(cli_pages_out_err_msg.edit, CliPagesOutErrMsgCfg, .key = opened->key,
                                        .changes = &change, .edits = &one, .count_u32 = 1u, .out = &out,
                                        .err_msg = &err_msg),
                             why);
    const unsigned long long start = line_start(opened, from);
    const unsigned long long end = line_start(opened, to);
    TEST_ASSERT_LESS_THAN_UINT64(EMBED_SIZEOF(s_text), (opened->size - (end - start)) + length);
    const MemoriaCfg moved = {.dst = s_text + start + length, .src = s_text + end, .bytes = opened->size - end};
    if ((start + length) > end)
    {
        memor.move_up(&moved);
    }
    else
    {
        memor.move_down(&moved);
    }
    memor.cpy(&(MemoriaCfg){.dst = s_text + start, .src = text, .bytes = length});
    opened->size = (opened->size - (end - start)) + length;
}

static void text_saved(const Opened *opened)
{
    char out_text[256];
    char why[ERR_MSG_MAX_LEN];
    VerbaLinea out = {out_text, EMBED_SIZEOF(out_text), 0ULL};
    VerbaLinea err_msg = {why, EMBED_SIZEOF(why), 0ULL};
    TEST_ASSERT_TRUE_MESSAGE(
        EMBED_CALL(cli_pages_path.save, CliPagesPathCfg, .key = opened->key, .out = &out, .err_msg = &err_msg), why);
}

// The save of the open text gave the branch the stamp of its new file, and a walk of the tree finds nothing to do
static void save_walked_nothing(const Opened *opened, const char *path)
{
    const char *const paths[1] = {path};
    long_waited();
    const Branched before = branch_declared(path);
    TEST_ASSERT_EQUAL_UINT64(cli_long_stamp(opened->full), before.written);
    EMBED_CALL(symbols_root.tree_branches_walk, SymbolsRootCfg, .root = s_tree, .paths = paths, .count = 1u);
    TEST_ASSERT_FALSE_MESSAGE(cli_long_going(), "no walk began for the save");
    const Branched after = branch_declared(path);
    TEST_ASSERT_FALSE(after.awaits);
    TEST_ASSERT_EQUAL_UINT64(before.hash, after.hash);
}

static void text_closed(const Opened *opened)
{
    EMBED_CALL(cli_pages.release, CliPagesCfg, .key = opened->key);
}

static Opened long_text_opened(const char *folder, const char *path, unsigned long long bytes, int walks)
{
    Opened opened = {.key = path, .random = 2463534242u};
    tree_made(folder);
    unsigned int next = 0u;
    VerbaLinea line = {s_text, EMBED_SIZEOF(s_text), 0ULL};
    functions_put(&line, &next, bytes);
    opened.size = line.at;
    written(path, line.at);
    if (walks)
    {
        walked();
    }
    text_opened(&opened, path);
    return opened;
}

// one leaf put into `leaves`: its bytes, what it is and its line
static void leaf_added(Names *leaves, const char *text, const CliLeaf *leaf)
{
    name_added(leaves, text + leaf->from, leaf->to - leaf->from);
    leaves->hash = (leaves->hash ^ leaf->is ^ ((unsigned long long)leaf->does << 56u)) * 0x100000001b3ULL;
    leaves->hash = (leaves->hash ^ leaf->line) * 0x100000001b3ULL;
}

// The parts that a search takes of the file at `path` have the leaves and the declarations of one read of s_text. The
// return is how many bytes the search colored for them
static unsigned long long search_is_whole(const char *path, unsigned long long size, const char *step)
{
    static CliLeafParts s_parts;
    char full[PATH_MAX_LEN];
    EMBED_CALL(root_internal.full, JupyterRootCtx, .root = s_tree, .relative = path, .joined = full);
    const unsigned long long before = cli_leaf_parts_bytes();
    Names found = {0u, 0ULL};
    Branched declared = {.path = path};
    TEST_ASSERT_TRUE_MESSAGE(cli_leaf_parts_begin(&s_parts, path, full, EMBED_NULL, 0ULL), step);
    s_parts.read.declared = declaration_walked;
    s_parts.read.declared_context = &declared;
    while (cli_leaf_parts_next(&s_parts))
    {
        for (unsigned int at = 0u; at < s_parts.read.count; at += 1u)
        {
            leaf_added(&found, s_parts.read.text, &s_parts.read.leaf[at]);
        }
    }
    TEST_ASSERT_FALSE_MESSAGE(s_parts.refused, step);
    cli_leaf_parts_end(&s_parts);
    const unsigned long long colored = cli_leaf_parts_bytes() - before;
    CliLeafRead read;
    Names whole = {0u, 0ULL};
    Branched walk = {.path = path};
    TEST_ASSERT_TRUE_MESSAGE(EMBED_CALL(cli_symbols_path_internal.leaves_declare, CliSymbolsPathCtx, .path = path,
                                        .state = "root", .text = s_text, .size = size, .read = &read,
                                        .each = declaration_walked, .context = &walk),
                             step);
    for (unsigned int at = 0u; at < read.count; at += 1u)
    {
        leaf_added(&whole, s_text, &read.leaf[at]);
    }
    g_platform_guard->buf_release(read.leaf, g_leaves_owner);
    TEST_ASSERT_GREATER_THAN_UINT_MESSAGE(1000u, whole.count, step);
    TEST_ASSERT_EQUAL_UINT_MESSAGE(whole.count, found.count, step);
    TEST_ASSERT_EQUAL_UINT64_MESSAGE(whole.hash, found.hash, step);
    TEST_ASSERT_GREATER_THAN_UINT_MESSAGE(100u, walk.count, step);
    TEST_ASSERT_EQUAL_UINT_MESSAGE(walk.count, declared.count, step);
    TEST_ASSERT_EQUAL_UINT64_MESSAGE(walk.hash, declared.hash, step);
    return colored;
}

void test_a_search_takes_the_leaves_of_the_walk_and_colors_nothing(void)
{
    Opened opened = long_text_opened("build/harness/symbols_long_search", "search.c", 2ULL << 20u, 1);
    TEST_ASSERT_EQUAL_UINT64_MESSAGE(0ULL, search_is_whole("search.c", opened.size, "the walk is over"),
                                     "the walk is over");
    // a search that begins in the middle of the walk waits for it
    const unsigned long long walked_before = cli_long_bytes();
    tree_forgotten();
    EMBED_CALL(symbols_root.tree_walk, SymbolsRootCfg, .root = s_tree);
    TEST_ASSERT_FALSE(tree_unwalked_within(20000ULL));
    TEST_ASSERT_EQUAL_UINT64_MESSAGE(0ULL, search_is_whole("search.c", opened.size, "in the walk"), "in the walk");
    TEST_ASSERT_GREATER_THAN_UINT64(walked_before, cli_long_bytes());
    text_closed(&opened);
    long_waited();
    tree_forgotten();
}

void test_a_search_of_an_open_text_colors_the_part_of_the_edit_alone(void)
{
    Opened opened = long_text_opened("build/harness/symbols_long_search_edited", "typed.c", 2ULL << 20u, 1);
    text_edited(&opened, 900ULL, 901ULL, "int typed_here(void);\nint and_here(void);\n", 42ULL);
    long_waited();
    const unsigned long long colored = search_is_whole("typed.c", opened.size, "an edit in the middle");
    TEST_ASSERT_GREATER_THAN_UINT64_MESSAGE(0ULL, colored, "the part of the edit");
    // a batch at a part of the walk ends with it, and the next part has its leaves
    TEST_ASSERT_LESS_THAN_UINT64_MESSAGE(3ULL << 16u, colored, "the other parts");
    text_closed(&opened);
    long_waited();
    tree_forgotten();
}

void test_a_last_line_longer_than_a_read_comes_whole_from_an_open_text(void)
{
    Opened opened = long_text_opened("build/harness/symbols_long_search_last", "last.c", 1200000ULL, 1);
    static char s_line[300100u];
    VerbaLinea line = {s_line, EMBED_SIZEOF(s_line), 0ULL};
    mmgr_line_put(&line, "int last(void) { return 0");
    while (line.at < 300000ULL)
    {
        mmgr_line_put(&line, " + 1234567890");
    }
    mmgr_line_put(&line, "; }");
    TEST_ASSERT_TRUE(mmgr_line_ok(&line));
    text_edited(&opened, text_lines(&opened) - 1ULL, text_lines(&opened) - 1ULL, s_line, line.at);
    long_waited();
    // with no walk the search has no parts to go by, and its first read of the line has too little room
    tree_forgotten();
    (void)search_is_whole("last.c", opened.size, "the last line");
    text_closed(&opened);
    long_waited();
    tree_forgotten();
}

void test_the_branch_of_an_open_text_follows_each_edit_and_a_save_walks_nothing(void)
{
    static char s_put[200000];
    Opened opened = long_text_opened("build/harness/symbols_long_follows", "follows.c", 2ULL << 20u, 1);
    for (unsigned int step = 0u; step < 24u; step += 1u)
    {
        char named[64];
        VerbaLinea name = {named, EMBED_SIZEOF(named), 0ULL};
        mmgr_line_put(&name, "step ");
        mmgr_line_decimal(&name, step, 1u);
        (void)mmgr_line_finish(&name);
        VerbaLinea put = {s_put, EMBED_SIZEOF(s_put), 0ULL};
        // some steps make more than one edit before the worker can take the first
        for (unsigned int edit = 0u; edit <= (step % 3u); edit += 1u)
        {
            const unsigned int lines = text_lines(&opened);
            const unsigned int from = next_random(&opened, lines - 1u);
            const unsigned int most = lines - 1u - from;
            unsigned int taken = next_random(&opened, 4u);
            put.at = 0ULL;
            switch (step % 6u)
            {
            case 0u:
                mmgr_line_put(&put, "int put_here(int n);\n");
                break;
            case 1u:
                taken = 1u + next_random(&opened, 3000u);
                break;
            case 2u:
                // the names after it are in a comment, up to the end of the next one
                mmgr_line_put(&put, "int opened; /* from here\n");
                break;
            case 3u:
                mmgr_line_put(&put, "end */ int after_the_end;\n");
                break;
            case 4u:
                for (unsigned int one = 0u; one < 5000u; one += 1u)
                {
                    mmgr_line_put(&put, "int pasted_");
                    mmgr_line_decimal(&put, one, 5u);
                    mmgr_line_put(&put, "(void);\n");
                }
                break;
            default:
                mmgr_line_put(&put, "\n\n");
                break;
            }
            text_edited(&opened, from, from + ((taken < most) ? taken : most), s_put, put.at);
        }
        branch_is_whole("follows.c", opened.size, named);
        if ((step % 5u) == 4u)
        {
            text_saved(&opened);
            save_walked_nothing(&opened, "follows.c");
            branch_is_whole("follows.c", opened.size, named);
        }
    }
    text_closed(&opened);
    tree_forgotten();
    long_waited();
}

void test_a_text_saved_at_once_after_its_edit_has_a_branch_that_no_walk_makes_again(void)
{
    Opened opened = long_text_opened("build/harness/symbols_long_at_once", "at_once.c", 2ULL << 20u, 1);
    for (unsigned int step = 0u; step < 4u; step += 1u)
    {
        text_edited(&opened, 100ULL * step, 100ULL * step, "int saved_at_once(void);\n", 25ULL);
        text_saved(&opened);
        save_walked_nothing(&opened, "at_once.c");
        branch_is_whole("at_once.c", opened.size, "saved at once");
    }
    // the file has the text, and thus its branch stays through the close and the next open
    text_closed(&opened);
    long_waited();
    save_walked_nothing(&opened, "at_once.c");
    text_opened(&opened, "at_once.c");
    text_edited(&opened, 9ULL, 9ULL, "int opened_again(void);\n", 24ULL);
    branch_is_whole("at_once.c", opened.size, "opened again");
    text_closed(&opened);
    long_waited();
    tree_forgotten();
}

void test_a_text_closed_with_no_save_gives_its_branch_back_to_the_file(void)
{
    Opened opened = long_text_opened("build/harness/symbols_long_closed", "closed.c", 2ULL << 20u, 1);
    const Branched file = branch_declared("closed.c");
    text_edited(&opened, 0ULL, 3000ULL, "int not_saved(void);\n", 21ULL);
    branch_is_whole("closed.c", opened.size, "edited");
    TEST_ASSERT_TRUE(file.hash != branch_declared("closed.c").hash);
    text_closed(&opened);
    long_waited();
    const Branched after = branch_declared("closed.c");
    TEST_ASSERT_EQUAL_UINT(file.count, after.count);
    TEST_ASSERT_EQUAL_UINT64(file.hash, after.hash);
    TEST_ASSERT_EQUAL_UINT64(cli_long_stamp(opened.full), after.written);
    tree_forgotten();
}

// another program puts functions after the end of the file, and s_text has them too
static void file_grown(Opened *opened, unsigned int *next, unsigned long long bytes)
{
    VerbaLinea line = {s_text, EMBED_SIZEOF(s_text), opened->size};
    functions_put(&line, next, bytes);
    platform_paused(20u);
    TEST_ASSERT_TRUE(platform_file_appended(opened->full, s_text + opened->size, line.at - opened->size));
    opened->size = line.at;
}

void test_the_branch_of_an_open_text_gets_the_lines_that_another_program_adds(void)
{
    static const char *const s_paths[1] = {"grows.c"};
    Opened opened = long_text_opened("build/harness/symbols_long_grows", "grows.c", 2ULL << 20u, 1);
    unsigned int next = 500000u;
    for (unsigned int step = 0u; step < 6u; step += 1u)
    {
        // the last growth is more than the pages read at once
        file_grown(&opened, &next, (step == 5u) ? (3ULL << 19u) : 3000ULL);
        const int watch_first = (step % 2u) == 0u;
        if (watch_first)
        {
            EMBED_CALL(symbols_root.tree_branches_walk, SymbolsRootCfg, .root = s_tree, .paths = s_paths, .count = 1u);
        }
        TEST_ASSERT_TRUE(cli_pages_grown(opened.key, opened.full));
        unsigned long long lines = 0ULL;
        TEST_ASSERT_TRUE(EMBED_CALL(cli_pages.whole, CliPagesCfg, .key = opened.key, .lines = &lines));
        platform_paused(20u);
        branch_is_whole("grows.c", opened.size, watch_first ? "the watch first" : "the text first");
        save_walked_nothing(&opened, "grows.c");
    }
    // a text that closes before it takes the new lines leaves them to a walk of the file
    file_grown(&opened, &next, 3000ULL);
    text_closed(&opened);
    long_waited();
    branch_is_whole("grows.c", opened.size, "closed");
    tree_forgotten();
}

void test_the_worker_colors_each_byte_of_a_long_file_one_time(void)
{
    static const char *const s_paths[1] = {"once.c"};
    const unsigned long long none = cli_long_bytes();
    s_code = 1;
    Opened opened = long_text_opened("build/harness/symbols_long_once", "once.c", 2ULL << 20u, 1);
    s_code = 0;
    TEST_ASSERT_EQUAL_UINT64_MESSAGE(opened.size, cli_long_bytes() - none, "the first walk");
    // a line at a time, for more times than the worker waits for one text, with the watch before the text and after it
    for (unsigned int step = 0u; step < 60u; step += 1u)
    {
        static const char s_line[] = "int one_more_line(void);\n";
        const unsigned long long length = EMBED_SIZEOF(s_line) - 1ULL;
        const unsigned long long before = cli_long_bytes();
        memor.cpy(&(MemoriaCfg){.dst = s_text + opened.size, .src = s_line, .bytes = length});
        opened.size += length;
        platform_paused(5u);
        TEST_ASSERT_TRUE(platform_file_appended(opened.full, s_line, length));
        if ((step % 2u) == 0u)
        {
            EMBED_CALL(symbols_root.tree_branches_walk, SymbolsRootCfg, .root = s_tree, .paths = s_paths, .count = 1u);
        }
        TEST_ASSERT_TRUE(cli_pages_grown(opened.key, opened.full));
        long_waited();
        EMBED_CALL(symbols_root.tree_branches_walk, SymbolsRootCfg, .root = s_tree, .paths = s_paths, .count = 1u);
        long_waited();
        TEST_ASSERT_EQUAL_UINT64_MESSAGE(length, cli_long_bytes() - before, "one line that came");
    }
    branch_is_whole("once.c", opened.size, "60 lines");
    // a key in the text walks no more than the part that it is in
    const unsigned long long before = cli_long_bytes();
    text_edited(&opened, 9ULL, 9ULL, "int typed_here(void);\n", 22ULL);
    long_waited();
    TEST_ASSERT_LESS_THAN_UINT64_MESSAGE(3ULL << 16u, cli_long_bytes() - before, "one key");
    branch_is_whole("once.c", opened.size, "typed");
    text_closed(&opened);
    long_waited();
    tree_forgotten();
}

// what the walks told of the files with no names: how many calls, and the reason and the path of the last
static embed_atomic_u32 s_unread_calls;

static embed_atomic_u32 s_unread_why;

static char s_unread_path[PATH_MAX_LEN];

static void unread_told(const char *path, SymbolsUnread why)
{
    memor.cpy(&(MemoriaCfg){.dst = s_unread_path,
                            .src = path,
                            .bytes = cellul.len(&(CatenaFinitaCfg){.src = path, .cap = POOL_BYTES - 1u}) + 1u});
    EMBED_ATOMIC_STORE(&s_unread_why, (embed_u32)why);
    (void)EMBED_ATOMIC_ADD_32(&s_unread_calls, 1u);
}

// `path` walked again as the watch asks for it, and the walks told `calls` times until then, the last time `why`
static void unread_is(const char *path, unsigned int calls, SymbolsUnread why, const char *step)
{
    const char *const paths[1] = {path};
    EMBED_CALL(symbols_root.tree_mirror, SymbolsRootCfg, .root = s_tree, .paths = paths, .count = 1u);
    EMBED_CALL(symbols_root.tree_branches_walk, SymbolsRootCfg, .root = s_tree, .paths = paths, .count = 1u);
    long_waited();
    TEST_ASSERT_EQUAL_UINT_MESSAGE(calls, EMBED_ATOMIC_LOAD(&s_unread_calls), step);
    if (calls != 0u)
    {
        TEST_ASSERT_EQUAL_UINT_MESSAGE((unsigned int)why, EMBED_ATOMIC_LOAD(&s_unread_why), step);
        TEST_ASSERT_EQUAL_STRING_MESSAGE(path, s_unread_path, step);
    }
}

// a file of `bytes` that no one can read, then can, then cannot again, and then goes with its folder
static void unread_followed(const char *folder, unsigned long long bytes)
{
    static const char s_path[] = "src/closed.c";
    tree_made(folder);
    char full[PATH_MAX_LEN];
    EMBED_CALL(root_internal.full, JupyterRootCtx, .root = s_tree, .relative = "src", .joined = full);
    (void)EMBED_CALL(query_folder_context_internal.folder_init, QueryFolderContextCtx, .folder = full);
    EMBED_CALL(root_internal.full, JupyterRootCtx, .root = s_tree, .relative = s_path, .joined = full);
    unsigned int next = 0u;
    VerbaLinea line = {s_text, EMBED_SIZEOF(s_text), 0ULL};
    functions_put(&line, &next, bytes);
    written(s_path, line.at);
    EMBED_ATOMIC_STORE(&s_unread_calls, 0u);
    symbols_unread_begin(unread_told);
    TEST_ASSERT_TRUE(platform_file_mode_set(full, 0u));
    walked();
    unread_is(s_path, 1u, SYMBOLS_UNREAD_FILE, "one row for a file that no one can read, and none for its next walk");
    TEST_ASSERT_EQUAL_UINT(0u, names_stored(s_path).count);
    TEST_ASSERT_TRUE(platform_file_mode_set(full, 0644u));
    unread_is(s_path, 2u, SYMBOLS_READ, "the row goes as the file has its names");
    TEST_ASSERT_EQUAL_UINT(next, names_stored(s_path).count);
    functions_put(&line, &next, 1u);
    written(s_path, line.at);
    TEST_ASSERT_TRUE(platform_file_mode_set(full, 0u));
    unread_is(s_path, 3u, SYMBOLS_UNREAD_FILE, "the row is there again");
    TEST_ASSERT_TRUE(platform_file_removed(full));
    EMBED_CALL(root_internal.full, JupyterRootCtx, .root = s_tree, .relative = "src", .joined = full);
    TEST_ASSERT_TRUE(platform_folder_removed(full));
    static const char *const s_folder[1] = {"src"};
    EMBED_CALL(symbols_root.tree_mirror, SymbolsRootCfg, .root = s_tree, .paths = s_folder, .count = 1u);
    TEST_ASSERT_EQUAL_UINT_MESSAGE(4u, EMBED_ATOMIC_LOAD(&s_unread_calls), "the row goes with the folder");
    TEST_ASSERT_EQUAL_UINT((unsigned int)SYMBOLS_READ, EMBED_ATOMIC_LOAD(&s_unread_why));
    TEST_ASSERT_EQUAL_STRING(s_path, s_unread_path);
    symbols_unread_begin(EMBED_NULL);
    tree_forgotten();
}

void test_the_walk_tells_of_a_short_file_that_it_cannot_read_and_of_its_return(void)
{
    unread_followed("build/harness/symbols_long_unread_short", 1ULL << 12u);
}

void test_the_walk_tells_of_a_long_file_that_it_cannot_read_and_of_its_return(void)
{
    unread_followed("build/harness/symbols_long_unread_long", 2ULL << 20u);
}

void test_edits_and_a_save_in_the_middle_of_the_first_walk_reach_the_branch(void)
{
    Opened opened = long_text_opened("build/harness/symbols_long_middle", "middle.c", 4ULL << 20u, 0);
    tree_forgotten();
    EMBED_CALL(symbols_root.tree_walk, SymbolsRootCfg, .root = s_tree);
    TEST_ASSERT_FALSE(tree_unwalked_within(20000ULL));
    TEST_ASSERT_TRUE_MESSAGE(cli_long_going(), "the first walk goes on");
    const unsigned int lines = text_lines(&opened);
    text_edited(&opened, 0ULL, 200ULL, "int at_the_start(void);\n", 24ULL);
    text_edited(&opened, lines - 1000ULL, lines - 900ULL, "int at_the_end(void);\n", 22ULL);
    text_saved(&opened);
    text_edited(&opened, 5000ULL, 5000ULL, "int after_the_save(void);\n", 26ULL);
    TEST_ASSERT_TRUE_MESSAGE(cli_long_going(), "the edits came in the first walk");
    save_walked_nothing(&opened, "middle.c");
    branch_is_whole("middle.c", opened.size, "after the first walk");
    text_closed(&opened);
    long_waited();
    tree_forgotten();
}

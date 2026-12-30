// tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
// SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
// test_cli_references.c: the cases of one source, named below.
// Each function of the source gets a case that shows what it does. The source:
// ui/cli/src/code/cli_references.c
//
// Its cases come from the first suite test_references.
//
// test_references.c: the tree lists the references of a name by file, and the callers of a function, each with its
// line. A file's row closes and opens its references, and a reference's row names its place. The tree finds the
// definition in effect. A rename writes the name in every file's view, and refuses a new name that is no name. A
// place on no name gives nothing, and the preview of a place reads the lines around it
#include "base/callback_cfg/callback_cfg.h"
#include "includes/develop/code/symbols.h"
#include "includes/develop/editor/view.h"
#include "ui/cli/src/code/references.h"
#include "ui/cli/src/editor/pages.h"
#include "ui/cli/src/editor/pages_follow.h"
#include "utils/test/src/ui/cli/unit/support/cli_unity.h"

static const char s_shape_text[] = "#ifndef SHAPE_H\n#define SHAPE_H\nint area(int side);\n#define SIDES 4\n#endif\n";

static const char s_area_text[] = "#include \"shape.h\"\nint area(int n)\n{\n    return n * n * SIDES;\n}\n";

static const char s_use_text[] =
    "#include \"shape.h\"\nint total(int n)\n{\n    int w = area(n) + SIDES;\n    return w + area(1);\n}\n";

static char s_tree[PATH_MAX_LEN];

static char s_why[ERR_MSG_MAX_LEN];

static VerbaLinea s_err_msg;

static int s_begun;

// the tree made once: a git repository of three C files under src
static void tree_begun(void)
{
    if (s_begun)
    {
        return;
    }
    s_begun = 1;
    cli_unity_folder("build/harness/references_tree", s_tree);
    const char *const init[2] = {"init", "-q"};
    cli_unity_git(s_tree, init, 2u);
    char src[PATH_MAX_LEN];
    EMBED_CALL(root_internal.full, JupyterRootCtx, .root = s_tree, .relative = "src", .joined = src);
    (void)EMBED_CALL(query_folder_context_internal.folder_init, QueryFolderContextCtx, .folder = src);
    cli_unity_file(s_tree, "src/shape.h", s_shape_text);
    cli_unity_file(s_tree, "src/area.c", s_area_text);
    cli_unity_file(s_tree, "src/use.c", s_use_text);
    const char *const add[2] = {"add", "-A"};
    cli_unity_git(s_tree, add, 2u);
    EMBED_CALL(symbols_context.tree_list, SymbolsContextCfg, .root = s_tree);
    // the tree's declarations read on the walk's thread, waited for as the window waits for them
    EMBED_CALL(symbols_root.tree_walk, SymbolsRootCfg, .root = s_tree);
    Wake pause = WAKE_INIT;
    const unsigned long long last_ms = clock_milliseconds() + 10000ULL;
    while (tree_unwalked() && (clock_milliseconds() < last_ms))
    {
        (void)EMBED_CALL(wake_internal.wake_wait_for, WakeCtx, .wake = &pause, .milliseconds_u64 = 5ULL);
    }
    TEST_ASSERT_FALSE_MESSAGE(tree_unwalked(), "the tree is walked");
}

void setUp(void)
{
    cli_unity_begun();
    s_err_msg = (VerbaLinea){s_why, EMBED_SIZEOF(s_why), 0ULL};
    tree_begun();
    cli_references_end();
}

void tearDown(void)
{
    cli_references_end();
}

// every view closed
static void views_closed(void)
{
    while (editor_view_count() != 0u)
    {
        view_file_close(&(ViewAtCfg){.at = editor_view_count() - 1u});
    }
}

// the search of `args` begun and its end taken: what it found, or -2 where it did not end
static int searched(const CliReferencesPlaceCfg *args)
{
    CliReferencesPlaceCfg asked = *args;
    asked.root = s_tree;
    cli_references_begin(&asked);
    const unsigned long long until = clock_milliseconds() + 20000ULL;
    int found = -2;
    asked.found_out = &found;
    int ended = cli_references_ended(&asked);
    while (!ended && (clock_milliseconds() < until))
    {
        EMBED_CALL(query_milliseconds_internal.pause, QueryMillisecondsCtx, .milliseconds = 1u);
        ended = cli_references_ended(&asked);
    }
    return found;
}

// the references of `area` at its call in use.c found: what the find answered
static int area_found(void)
{
    return searched(&(CliReferencesPlaceCfg){.path = "src/use.c", .line = 3u, .col = 12u, .err_msg = &s_err_msg});
}

void test_the_references_of_a_name_are_listed_by_file(void)
{
    (void)mmgr_line_finish(&s_err_msg);
    TEST_ASSERT_EQUAL_INT_MESSAGE(1, area_found(), s_why);
    // three files and four references: a row a file and a row a reference
    TEST_ASSERT_EQUAL_UINT(7u, cli_references_rows());
    CliReferenceRow row;
    TEST_ASSERT_TRUE(cli_references_row(&(CliReferencesAtRowCfg){.at = 0u, .row = &row}));
    TEST_ASSERT_EQUAL_UINT(CLI_REFERENCES_ROW_FILE, row.type);
    TEST_ASSERT_TRUE(row.open);
    TEST_ASSERT_EQUAL_UINT64(4ULL, row.folder_length);
    CLI_TEST_ASSERT_TEXT("src/", row.path, row.folder_length);
    unsigned long long length = 0ULL;
    char copied[ERR_MSG_MAX_LEN];
    const char *const report =
        cli_references_report(&(CliReferencesLengthCfg){.length_out = &length, .text_out = copied});
    CLI_TEST_ASSERT_TEXT("4 references to area in 3 files", report, length);
    TEST_ASSERT_FALSE(cli_references_row(&(CliReferencesAtRowCfg){.at = 7u, .row = &row}));
}

void test_a_reference_row_names_its_place_and_marks_the_name(void)
{
    TEST_ASSERT_EQUAL_INT(1, area_found());
    CliReferenceRow row;
    TEST_ASSERT_TRUE(cli_references_row(&(CliReferencesAtRowCfg){.at = 1u, .row = &row}));
    TEST_ASSERT_EQUAL_UINT(CLI_REFERENCES_ROW_PLACE, row.type);
    TEST_ASSERT_EQUAL_UINT64(4ULL, row.match_length);
    CLI_TEST_ASSERT_TEXT("area", row.text + row.match_at, row.match_length);
    TEST_ASSERT_EQUAL_UINT64(row.to - row.col, row.match_length);
    // a press on a reference's row opens its file at its place
    CliReferenceRow pressed;
    TEST_ASSERT_TRUE(cli_references_press(&(CliReferencesAtRowCfg){.at = 1u, .row = &pressed}));
    TEST_ASSERT_EQUAL_UINT64(row.line, pressed.line);
}

void test_the_callers_of_a_function_are_listed_by_file_with_each_callers_line(void)
{
    // the callers of area asked at its definition's line in area.c: total in use.c calls it
    const int found = searched(
        &(CliReferencesPlaceCfg){.path = "src/area.c", .line = 1u, .col = 4u, .callers = 1, .err_msg = &s_err_msg});
    (void)mmgr_line_finish(&s_err_msg);
    TEST_ASSERT_EQUAL_INT_MESSAGE(1, found, s_why);
    TEST_ASSERT_EQUAL_UINT(2u, cli_references_rows());
    unsigned long long length = 0ULL;
    char copied[ERR_MSG_MAX_LEN];
    const char *const report =
        cli_references_report(&(CliReferencesLengthCfg){.length_out = &length, .text_out = copied});
    CLI_TEST_ASSERT_TEXT("1 caller in 1 file", report, length);
    CliReferenceRow row;
    TEST_ASSERT_TRUE(cli_references_row(&(CliReferencesAtRowCfg){.at = 1u, .row = &row}));
    TEST_ASSERT_EQUAL_UINT(CLI_REFERENCES_ROW_PLACE, row.type);
    TEST_ASSERT_EQUAL_UINT64(1ULL, row.line);
    CLI_TEST_ASSERT_TEXT("int total(int n)", row.text, row.text_length);
    CLI_TEST_ASSERT_TEXT("total", row.text + row.match_at, row.match_length);
    // the report gives the name that the callers call
    char name[NAME_MAX_LEN];
    (void)cli_references_report(&(CliReferencesLengthCfg){.length_out = &length, .text_out = copied, .name_out = name});
    TEST_ASSERT_EQUAL_STRING("area", name);
}

void test_the_lines_around_a_place_are_read_for_its_preview(void)
{
    views_closed();
    CliReferencesPreview preview;
    TEST_ASSERT_EQUAL_INT(1, cli_references_preview(&(CliReferencesPlaceCfg){
                                 .root = s_tree, .path = "src/use.c", .line = 3u, .preview_out = &preview}));
    // the place is near the top. The preview thus starts at the first line and holds the file's six lines
    TEST_ASSERT_EQUAL_UINT64(0ULL, preview.first);
    TEST_ASSERT_EQUAL_UINT(6u, preview.count);
    CLI_TEST_ASSERT_TEXT("    int w = area(n) + SIDES;", preview.text[3], preview.length[3]);
    CLI_TEST_ASSERT_TEXT("}", preview.text[5], preview.length[5]);
    TEST_ASSERT_EQUAL_INT(0, cli_references_preview(&(CliReferencesPlaceCfg){
                                 .root = s_tree, .path = "src/none.c", .line = 0u, .preview_out = &preview}));
    TEST_ASSERT_EQUAL_UINT(0u, preview.count);
}

void test_a_file_row_pressed_closes_and_opens_its_references(void)
{
    TEST_ASSERT_EQUAL_INT(1, area_found());
    CliReferenceRow first;
    TEST_ASSERT_TRUE(cli_references_row(&(CliReferencesAtRowCfg){.at = 0u, .row = &first}));
    const unsigned int count = first.count;
    CliReferenceRow row;
    TEST_ASSERT_FALSE(cli_references_press(&(CliReferencesAtRowCfg){.at = 0u, .row = &row}));
    TEST_ASSERT_EQUAL_UINT(7u - count, cli_references_rows());
    TEST_ASSERT_TRUE(cli_references_row(&(CliReferencesAtRowCfg){.at = 0u, .row = &row}));
    TEST_ASSERT_FALSE(row.open);
    TEST_ASSERT_TRUE(cli_references_row(&(CliReferencesAtRowCfg){.at = 1u, .row = &row}));
    TEST_ASSERT_EQUAL_UINT(CLI_REFERENCES_ROW_FILE, row.type);
    TEST_ASSERT_FALSE(cli_references_press(&(CliReferencesAtRowCfg){.at = 0u, .row = &row}));
    TEST_ASSERT_EQUAL_UINT(7u, cli_references_rows());
}

void test_the_table_stays_until_a_search_ends_and_the_last_search_alone_shows(void)
{
    int found = -2;
    CliReferencesPlaceCfg use = {
        .path = "src/use.c", .line = 3u, .col = 12u, .root = s_tree, .err_msg = &s_err_msg, .found_out = &found};
    TEST_ASSERT_FALSE(cli_references_reading());
    TEST_ASSERT_FALSE(cli_references_ended(&use));
    TEST_ASSERT_EQUAL_INT(1, area_found());
    TEST_ASSERT_EQUAL_UINT(7u, cli_references_rows());
    // the search of the callers takes the place of the search of no name, and the rows stay up to its end
    cli_references_begin(&(CliReferencesPlaceCfg){.path = "src/use.c", .line = 2u, .col = 0u, .root = s_tree});
    TEST_ASSERT_TRUE(cli_references_reading());
    TEST_ASSERT_EQUAL_UINT(7u, cli_references_rows());
    TEST_ASSERT_EQUAL_INT(1, searched(&(CliReferencesPlaceCfg){
                                 .path = "src/area.c", .line = 1u, .col = 4u, .callers = 1, .err_msg = &s_err_msg}));
    TEST_ASSERT_EQUAL_UINT(2u, cli_references_rows());
    TEST_ASSERT_FALSE(cli_references_reading());
    // the search of a tree that the window left changes no row
    cli_references_begin(&use);
    use.root = "elsewhere";
    found = -2;
    const unsigned long long until = clock_milliseconds() + 20000ULL;
    while (cli_references_reading() && (clock_milliseconds() < until))
    {
        TEST_ASSERT_FALSE(cli_references_ended(&use));
        EMBED_CALL(query_milliseconds_internal.pause, QueryMillisecondsCtx, .milliseconds = 1u);
    }
    TEST_ASSERT_FALSE(cli_references_reading());
    TEST_ASSERT_EQUAL_INT(-2, found);
    TEST_ASSERT_EQUAL_UINT(2u, cli_references_rows());
}

void test_a_place_on_no_name_gives_no_references(void)
{
    TEST_ASSERT_EQUAL_INT(
        0, searched(&(CliReferencesPlaceCfg){.path = "src/use.c", .line = 2u, .col = 0u, .err_msg = &s_err_msg}));
    TEST_ASSERT_EQUAL_UINT(0u, cli_references_rows());
    unsigned long long length = 0ULL;
    char copied[ERR_MSG_MAX_LEN];
    const char *const report =
        cli_references_report(&(CliReferencesLengthCfg){.length_out = &length, .text_out = copied});
    CLI_TEST_ASSERT_TEXT("No references", report, length);
}

void test_a_rename_writes_the_name_in_every_files_view(void)
{
    views_closed();
    const int opened = view_file_open(s_tree, "src/use.c", 20u, 80u, EMBED_NULL, &s_err_msg);
    (void)mmgr_line_finish(&s_err_msg);
    TEST_ASSERT_TRUE_MESSAGE(opened >= 0, s_why);
    unsigned int files = 0u;
    (void)mmgr_line_finish(&s_err_msg);
    TEST_ASSERT_EQUAL_INT_MESSAGE(4,
                                  cli_references_rename(&(CliReferencesPlaceCfg){.path = "src/use.c",
                                                                                 .line = 3u,
                                                                                 .col = 12u,
                                                                                 .name = "extent",
                                                                                 .root = s_tree,
                                                                                 .rows = 20u,
                                                                                 .columns = 80u,
                                                                                 .files_out = &files,
                                                                                 .err_msg = &s_err_msg}),
                                  s_why);
    TEST_ASSERT_EQUAL_UINT(3u, files);
    // the save writes the two files with no view and closes them again; use.c stays the view displayed, changed
    TEST_ASSERT_EQUAL_UINT(1u, editor_view_count());
    TEST_ASSERT_EQUAL_INT(0, editor_view_displayed());
    TEST_ASSERT_EQUAL_UINT(0u, cli_references_rows());
    TEST_ASSERT_TRUE(view_file_open(s_tree, "src/area.c", 20u, 80u, EMBED_NULL, &s_err_msg) >= 0);
    TEST_ASSERT_TRUE(view_file_open(s_tree, "src/shape.h", 20u, 80u, EMBED_NULL, &s_err_msg) >= 0);
    char path[PATH_MAX_LEN];
    for (unsigned int at = 0u; at < 3u; at += 1u)
    {
        char key[NAME_MAX_LEN];
        TEST_ASSERT_TRUE(editor_view_key(&(ViewAtCfg){.at = at, .key_out = key}) &&
                         view_path_at(&(ViewAtCfg){.at = at, .path_out = path}));
        const ViewFrame *const frame = cli_unity_frame(key);
        TEST_ASSERT_NOT_NULL(frame);
        const char *const text = frame->bytes;
        int extent_found = 0;
        for (unsigned int row = 0u; row < frame->count; row += 1u)
        {
            const char *const line = text + frame->row[row].text;
            for (unsigned long long col = 0ULL; col + 6ULL <= frame->row[row].length; col += 1ULL)
            {
                extent_found =
                    extent_found || (memor.cmp(&(MemoriaCfg){.src = line + col, .other = "extent", .bytes = 6u}) == 0);
            }
        }
        TEST_ASSERT_TRUE_MESSAGE(extent_found, path);
    }
    views_closed();
}

// whether the file at `path` of the tree has the bytes of `text` alone
static int file_is(const char *path, const char *text)
{
    static char s_read[256u << 10u];
    char full[PATH_MAX_LEN];
    unsigned long long size = 0ULL;
    EMBED_CALL(root_internal.full, JupyterRootCtx, .root = s_tree, .relative = path, .joined = full);
    unsigned char *const bytes = EMBED_CALL(path_internal.file_alloc, CommandLinePathCtx, .path = full,
                                            .size_pointer = &size, .owner = g_code_owner);
    TEST_ASSERT_NOT_NULL_MESSAGE(bytes, path);
    TEST_ASSERT_LESS_THAN_UINT64(EMBED_SIZEOF(s_read), size);
    memor.cpy(&(MemoriaCfg){.dst = s_read, .src = bytes, .bytes = (embed_word)size});
    s_read[size] = '\0';
    g_platform_guard->buf_release(bytes, g_code_owner);
    return cellul.eq(&(CatenaFinitaCfg){.src = s_read, .other = text, .cap = EMBED_SIZEOF(s_read)});
}

// a tree of a file under src/zone that takes no write, which the rename comes to after all the others
static char s_many_text[200u << 10u];

static void refused_tree_begun(int refused)
{
    char folder[PATH_MAX_LEN];
    char file[PATH_MAX_LEN];
    EMBED_CALL(root_internal.full, JupyterRootCtx, .root = s_tree, .relative = "src/zone", .joined = folder);
    EMBED_CALL(root_internal.full, JupyterRootCtx, .root = s_tree, .relative = "src/zone/late.c", .joined = file);
    if (refused)
    {
        s_begun = 0;
        tree_begun();
        (void)EMBED_CALL(query_folder_context_internal.folder_init, QueryFolderContextCtx, .folder = folder);
        cli_unity_file(s_tree, "src/zone/late.c", "#include \"../shape.h\"\nint late(void) { return area(9); }\n");
        // more uses than one step has, and lines with more than one use
        VerbaLinea line = {s_many_text, EMBED_SIZEOF(s_many_text), 0ULL};
        mmgr_line_put(&line, "#include \"shape.h\"\nint many(void)\n{\n    int n = 0;\n");
        for (unsigned int at = 0u; at < 2100u; at += 1u)
        {
            mmgr_line_put(&line, "    n += area(1) * area(area(2)); // of it\n");
        }
        mmgr_line_put(&line, "    return n;\n}\n");
        TEST_ASSERT_TRUE(mmgr_line_ok(&line));
        (void)mmgr_line_finish(&line);
        cli_unity_file(s_tree, "src/many.c", s_many_text);
        tree_forgotten();
        EMBED_CALL(symbols_context.tree_list, SymbolsContextCfg, .root = s_tree);
        EMBED_CALL(symbols_root.tree_walk, SymbolsRootCfg, .root = s_tree);
        TEST_ASSERT_FALSE(tree_unwalked_within(20000ULL));
    }
    TEST_ASSERT_TRUE(platform_file_mode_set(file, refused ? 0400u : 0644u));
    TEST_ASSERT_TRUE(platform_file_mode_set(folder, refused ? 0500u : 0755u));
    if (!refused)
    {
        s_begun = 0;
        tree_begun();
        tree_forgotten();
        EMBED_CALL(symbols_context.tree_list, SymbolsContextCfg, .root = s_tree);
        EMBED_CALL(symbols_root.tree_walk, SymbolsRootCfg, .root = s_tree);
        TEST_ASSERT_FALSE(tree_unwalked_within(20000ULL));
    }
}

void test_a_rename_that_a_file_refuses_leaves_every_file_as_it_was(void)
{
#if defined(_WIN32)
    TEST_IGNORE_MESSAGE("a mode of a folder refuses no write on Windows");
#endif
    views_closed();
    refused_tree_begun(1);
    TEST_ASSERT_TRUE(view_file_open(s_tree, "src/area.c", 20u, 80u, EMBED_NULL, &s_err_msg) >= 0);
    unsigned int files = 9u;
    s_err_msg.at = 0ULL;
    const int renamed = cli_references_rename(&(CliReferencesPlaceCfg){.path = "src/use.c",
                                                                       .line = 3u,
                                                                       .col = 12u,
                                                                       .name = "extent",
                                                                       .root = s_tree,
                                                                       .rows = 20u,
                                                                       .columns = 80u,
                                                                       .files_out = &files,
                                                                       .err_msg = &s_err_msg});
    (void)mmgr_line_finish(&s_err_msg);
    char key[NAME_MAX_LEN];
    const unsigned int open = editor_view_count();
    const int there = editor_view_key(&(ViewAtCfg){.at = 0u, .key_out = key});
    const int modified = there && EMBED_CALL(view_table.modified, ViewCfg, .key = key);
    const int same = file_is("src/shape.h", s_shape_text) && file_is("src/area.c", s_area_text) &&
                     file_is("src/use.c", s_use_text) && file_is("src/many.c", s_many_text);
    // the modes go back before a check can end the case, or the next run cannot empty the folder
    refused_tree_begun(0);
    TEST_ASSERT_EQUAL_INT_MESSAGE(-1, renamed, s_why);
    TEST_ASSERT_EQUAL_UINT(0u, files);
    CLI_TEST_ASSERT_CONTAINS("nothing is renamed: ", s_why);
    CLI_TEST_ASSERT_CONTAINS("late.c", s_why);
    TEST_ASSERT_TRUE_MESSAGE(same, "each file has its old text");
    TEST_ASSERT_EQUAL_UINT(1u, open);
    TEST_ASSERT_TRUE(there);
    TEST_ASSERT_FALSE_MESSAGE(modified, "the tab that was open has no change");
    views_closed();
}

// a file of the tree with the name `area` on its first line and then more leaves than a walk holds
static void long_file_written(void)
{
    static char s_long[(2u << 20u) + 64u];
    VerbaLinea line = {s_long, EMBED_SIZEOF(s_long), 0ULL};
    mmgr_line_put(&line, "#include \"shape.h\"\nint far_use(void) { return area(2); }\nint many[] = {");
    while (line.at < (2ULL << 20u))
    {
        mmgr_line_put(&line, "1,2,3,4,5,6,7,8,");
    }
    mmgr_line_put(&line, "0};\n");
    (void)mmgr_line_finish(&line);
    cli_unity_file(s_tree, "src/long.c", s_long);
}

void test_a_file_that_the_search_cannot_read_is_named_and_a_rename_then_writes_nothing(void)
{
    views_closed();
    // the rename of another case can leave another name in the files
    s_begun = 0;
    tree_begun();
    long_file_written();
    tree_forgotten();
    EMBED_CALL(symbols_context.tree_list, SymbolsContextCfg, .root = s_tree);
    EMBED_CALL(symbols_root.tree_walk, SymbolsRootCfg, .root = s_tree);
    TEST_ASSERT_FALSE(tree_unwalked_within(20000ULL));
    TEST_ASSERT_EQUAL_INT_MESSAGE(1, area_found(), s_why);
    unsigned long long length = 0ULL;
    char copied[ERR_MSG_MAX_LEN];
    const char *const report =
        cli_references_report(&(CliReferencesLengthCfg){.length_out = &length, .text_out = copied});
    CLI_TEST_ASSERT_TEXT("4 references to area in 3 files. src/long.c has the name too, and tabvla cannot read that "
                         "file whole",
                         report, length);
    unsigned int files = 0u;
    s_err_msg.at = 0ULL;
    TEST_ASSERT_EQUAL_INT(-1, cli_references_rename(&(CliReferencesPlaceCfg){.path = "src/use.c",
                                                                             .line = 3u,
                                                                             .col = 12u,
                                                                             .name = "extent",
                                                                             .root = s_tree,
                                                                             .rows = 20u,
                                                                             .columns = 80u,
                                                                             .files_out = &files,
                                                                             .err_msg = &s_err_msg}));
    (void)mmgr_line_finish(&s_err_msg);
    TEST_ASSERT_EQUAL_STRING("nothing is renamed: src/long.c has the name too, and tabvla cannot read that file whole",
                             s_why);
    TEST_ASSERT_EQUAL_UINT(0u, editor_view_count());
    // a place in the long file itself says so too, and not that no name is there
    s_err_msg.at = 0ULL;
    TEST_ASSERT_EQUAL_INT(
        -1, searched(&(CliReferencesPlaceCfg){.path = "src/long.c", .line = 1u, .col = 28u, .err_msg = &s_err_msg}));
    (void)mmgr_line_finish(&s_err_msg);
    TEST_ASSERT_EQUAL_STRING("tabvla cannot read src/long.c whole", s_why);
    // the other cases read the tree of three files
    tree_forgotten();
    s_begun = 0;
}

void test_a_use_past_the_end_of_what_the_colorer_reads_of_a_line_names_its_file(void)
{
    views_closed();
    s_begun = 0;
    tree_begun();
    static char s_far[700000u];
    VerbaLinea line = {s_far, EMBED_SIZEOF(s_far), 0ULL};
    mmgr_line_put(&line, "#include \"shape.h\"\nint near(void) { return area(4); }\nint far(void) { return /*");
    while (line.at < 600000ULL)
    {
        mmgr_line_put(&line, " a long comment");
    }
    mmgr_line_put(&line, "*/ area(5); }\n");
    (void)mmgr_line_finish(&line);
    cli_unity_file(s_tree, "src/far.c", s_far);
    tree_forgotten();
    EMBED_CALL(symbols_context.tree_list, SymbolsContextCfg, .root = s_tree);
    EMBED_CALL(symbols_root.tree_walk, SymbolsRootCfg, .root = s_tree);
    TEST_ASSERT_FALSE(tree_unwalked_within(20000ULL));
    TEST_ASSERT_EQUAL_INT_MESSAGE(1, area_found(), s_why);
    unsigned long long length = 0ULL;
    char copied[ERR_MSG_MAX_LEN];
    const char *const report =
        cli_references_report(&(CliReferencesLengthCfg){.length_out = &length, .text_out = copied});
    // the use before that end comes with the others
    CLI_TEST_ASSERT_TEXT("5 references to area in 4 files. src/far.c has the name too, and tabvla cannot read that "
                         "file whole",
                         report, length);
    tree_forgotten();
    s_begun = 0;
}

// a file past 1 MiB: a use of `area` on its first lines, one in its middle and one on its last lines. A function
// before the last use has a local of that name. The bytes of the file go to `s_wide`, and their count is the result
#define WIDE_MAX (4u << 20u)
static char s_wide[WIDE_MAX];
static unsigned long long wide_file_written(void)
{
    VerbaLinea line = {s_wide, EMBED_SIZEOF(s_wide), 0ULL};
    mmgr_line_put(&line, "#include \"shape.h\"\nint early(void)\n{\n    return area(1);\n}\n");
    int middle = 0;
    for (unsigned int at = 0u; line.at < (3ULL << 20u); at += 1u)
    {
        mmgr_line_put(&line, "int fill_");
        mmgr_line_decimal(&line, at, 1u);
        const int here = !middle && (line.at > (3ULL << 19u));
        mmgr_line_put(&line, here ? "(int one)\n{\n    return one + area(2);\n}\n"
                                  : "(int one)\n{\n    /* a comment on area */\n    return one + 1;\n}\n");
        middle |= here;
    }
    mmgr_line_put(&line, "int shadow(int area)\n{\n    return area + 1;\n}\n");
    mmgr_line_put(&line, "int late(void)\n{\n    return area(3);\n}\n");
    (void)mmgr_line_finish(&line);
    cli_unity_file(s_tree, "src/wide.c", s_wide);
    return line.at;
}

// how many times `text` is in the `size` bytes of `bytes`
static unsigned int times_in(const char *bytes, unsigned long long size, const char *text)
{
    const unsigned long long length = cellul.len(&(CatenaFinitaCfg){.src = text, .cap = 64u});
    unsigned int times = 0u;
    for (unsigned long long at = 0ULL; (at + length) <= size; at += 1ULL)
    {
        times +=
            (memor.cmp(&(MemoriaCfg){.src = bytes + at, .other = text, .bytes = (embed_word)length}) == 0) ? 1u : 0u;
    }
    return times;
}

// the name `area` renamed to `extent` from its call in use.c, and how many places it wrote
static int extent_written(unsigned int *files)
{
    s_err_msg.at = 0ULL;
    const int wrote = cli_references_rename(&(CliReferencesPlaceCfg){.path = "src/use.c",
                                                                     .line = 3u,
                                                                     .col = 12u,
                                                                     .name = "extent",
                                                                     .root = s_tree,
                                                                     .rows = 20u,
                                                                     .columns = 80u,
                                                                     .files_out = files,
                                                                     .err_msg = &s_err_msg});
    (void)mmgr_line_finish(&s_err_msg);
    return wrote;
}

static void wide_tree_begun(void)
{
    views_closed();
    s_begun = 0;
    tree_begun();
    (void)wide_file_written();
    tree_forgotten();
    EMBED_CALL(symbols_context.tree_list, SymbolsContextCfg, .root = s_tree);
    EMBED_CALL(symbols_root.tree_walk, SymbolsRootCfg, .root = s_tree);
    TEST_ASSERT_FALSE(tree_unwalked_within(20000ULL));
}

void test_a_rename_writes_each_use_in_a_long_file_and_no_local_of_the_name(void)
{
    wide_tree_begun();
    unsigned int files = 0u;
    TEST_ASSERT_EQUAL_INT_MESSAGE(7, extent_written(&files), s_why);
    TEST_ASSERT_EQUAL_UINT(4u, files);
    char full[PATH_MAX_LEN];
    EMBED_CALL(root_internal.full, JupyterRootCtx, .root = s_tree, .relative = "src/wide.c", .joined = full);
    unsigned long long size = 0ULL;
    TEST_ASSERT_TRUE(platform_file_read_at(full, 0ULL, (unsigned char *)s_wide, EMBED_SIZEOF(s_wide), &size));
    TEST_ASSERT_EQUAL_UINT(3u, times_in(s_wide, size, "extent"));
    TEST_ASSERT_EQUAL_UINT(1u, times_in(s_wide, size, "return extent(1);"));
    TEST_ASSERT_EQUAL_UINT(1u, times_in(s_wide, size, "return one + extent(2);"));
    TEST_ASSERT_EQUAL_UINT(1u, times_in(s_wide, size, "return extent(3);"));
    TEST_ASSERT_EQUAL_UINT(1u, times_in(s_wide, size, "int shadow(int area)\n{\n    return area + 1;"));
    views_closed();
    tree_forgotten();
    s_begun = 0;
}

void test_a_rename_writes_the_right_places_of_a_long_file_open_with_an_edit(void)
{
    wide_tree_begun();
    s_err_msg.at = 0ULL;
    const int opened = view_file_open(s_tree, "src/wide.c", 20u, 80u, EMBED_NULL, &s_err_msg);
    TEST_ASSERT_TRUE(opened >= 0);
    char key[NAME_MAX_LEN];
    TEST_ASSERT_TRUE(editor_view_key(&(ViewAtCfg){.at = (unsigned int)opened, .key_out = key}));
    unsigned long long lines = 0ULL;
    TEST_ASSERT_TRUE(EMBED_CALL(cli_pages_whole, CliPagesCfg, .key = key, .lines = &lines));
    // two lines that the file on the disk does not have, and the second one uses the name
    const ViewInput edit = {.type = VIEW_REPLACE,
                            .text = "int new_one(void) {\n    return area(9); }\n",
                            .length = 42ULL,
                            .from = {1ULL, 0ULL},
                            .to = {1ULL, 0ULL}};
    TEST_ASSERT_TRUE(
        EMBED_CALL(view_input_table.input, ViewInputCfg, .key = key, .input = &edit, .err_msg = &s_err_msg));
    unsigned int files = 0u;
    TEST_ASSERT_EQUAL_INT_MESSAGE(8, extent_written(&files), s_why);
    TEST_ASSERT_EQUAL_UINT(4u, files);
    char full[PATH_MAX_LEN];
    EMBED_CALL(root_internal.full, JupyterRootCtx, .root = s_tree, .relative = "src/wide.c", .joined = full);
    // the open text comes a run of lines at a time
    unsigned long long size = 0ULL;
    CliPagesFollowRead read = {.from = 0ULL, .to = 0xffffffffULL};
    while (!read.ended)
    {
        read.text = s_wide + size;
        read.capacity = WIDE_MAX - size;
        read.enough = read.capacity;
        TEST_ASSERT_TRUE(cli_pages_open_read(full, &read));
        TEST_ASSERT_TRUE(read.ended || (read.lines != 0ULL));
        size += read.size;
        read.from += read.lines;
    }
    TEST_ASSERT_EQUAL_UINT(4u, times_in(s_wide, size, "extent"));
    TEST_ASSERT_EQUAL_UINT(1u, times_in(s_wide, size, "return extent(9);"));
    TEST_ASSERT_EQUAL_UINT(1u, times_in(s_wide, size, "return extent(1);"));
    TEST_ASSERT_EQUAL_UINT(1u, times_in(s_wide, size, "return one + extent(2);"));
    TEST_ASSERT_EQUAL_UINT(1u, times_in(s_wide, size, "return extent(3);"));
    views_closed();
    tree_forgotten();
    s_begun = 0;
}

void test_a_rename_to_no_name_is_refused(void)
{
    unsigned int files = 0u;
    TEST_ASSERT_EQUAL_INT(0, cli_references_rename(&(CliReferencesPlaceCfg){.path = "src/use.c",
                                                                            .line = 3u,
                                                                            .col = 12u,
                                                                            .name = "9x",
                                                                            .root = s_tree,
                                                                            .rows = 20u,
                                                                            .columns = 80u,
                                                                            .files_out = &files,
                                                                            .err_msg = &s_err_msg}));
    TEST_ASSERT_TRUE(mmgr_line_finish(&s_err_msg) > 0ULL);
}

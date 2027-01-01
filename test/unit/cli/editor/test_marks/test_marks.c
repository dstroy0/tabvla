// tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
// SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
// test_marks.c: the cases of one source, named below.
// Each function of the source gets a case that shows what it does. The source:
// src/cli/editor/marks.c
//
// Its cases come from the first suite test_marks.
//
// test_marks.c: a file turns marked and let go, and marks keep their order. A mark moves up a place. A mark let go
// leaves the rest in order
#include "src/cli/editor/marks.h"
#include "test/support/cli/cli_unity.h"

static char s_why[ERR_MSG_MAX_LEN];

static VerbaLinea s_err_msg;

void setUp(void)
{
    cli_unity_begun();
    s_err_msg = (VerbaLinea){s_why, EMBED_SIZEOF(s_why), 0ULL};
    // a list with no tree saves nothing
    EMBED_CALL(cli_marks.begin, CliMarksCfg, .root = EMBED_NULL);
}

void tearDown(void)
{
}

// the path at the place `at` is `required`
static void mark_is(unsigned int at, const char *required)
{
    char path[PATH_MAX_LEN];
    TEST_ASSERT_TRUE(EMBED_CALL(cli_marks.at, CliMarksCfg, .at = at, .path_out = path));
    TEST_ASSERT_EQUAL_STRING(required, path);
}

void test_a_file_turns_marked_and_let_go(void)
{
    TEST_ASSERT_EQUAL_INT(1, EMBED_CALL(cli_marks.toggle, CliMarksCfg, .path = "a.c", .err_msg = &s_err_msg));
    TEST_ASSERT_EQUAL_UINT(0u, EMBED_CALL(cli_marks.place, CliMarksCfg, .path = "a.c"));
    TEST_ASSERT_EQUAL_INT(0, EMBED_CALL(cli_marks.toggle, CliMarksCfg, .path = "a.c", .err_msg = &s_err_msg));
    TEST_ASSERT_EQUAL_UINT(CLI_MARKS_MAX, EMBED_CALL(cli_marks.place, CliMarksCfg, .path = "a.c"));
    TEST_ASSERT_EQUAL_UINT(0u, cli_marks_count());
}

void test_marks_hold_their_order_and_move_up(void)
{
    (void)EMBED_CALL(cli_marks.toggle, CliMarksCfg, .path = "a.c", .err_msg = &s_err_msg);
    (void)EMBED_CALL(cli_marks.toggle, CliMarksCfg, .path = "b.c", .err_msg = &s_err_msg);
    (void)EMBED_CALL(cli_marks.toggle, CliMarksCfg, .path = "c.c", .err_msg = &s_err_msg);
    mark_is(0u, "a.c");
    mark_is(2u, "c.c");
    TEST_ASSERT_TRUE(EMBED_CALL(cli_marks.up, CliMarksCfg, .path = "c.c", .err_msg = &s_err_msg));
    mark_is(1u, "c.c");
    mark_is(2u, "b.c");
    // the first mark moves no further up
    TEST_ASSERT_FALSE(EMBED_CALL(cli_marks.up, CliMarksCfg, .path = "a.c", .err_msg = &s_err_msg));
    // a let go mark leaves the rest in order
    TEST_ASSERT_TRUE(EMBED_CALL(cli_marks.let_go, CliMarksCfg, .path = "a.c", .err_msg = &s_err_msg));
    mark_is(0u, "c.c");
    mark_is(1u, "b.c");
    TEST_ASSERT_FALSE(EMBED_CALL(cli_marks.at, CliMarksCfg, .at = 2u, .path_out = s_why));
}

// The list begun for the tree `root` with what the home folder holds
static void begun_from(const char *home, const char *root)
{
    StateEntries entries = state_entries_alloc(&(StateEntriesCfg){.folder = home, .owner = g_checks_owner});
    EMBED_CALL(cli_marks.begin, CliMarksCfg, .root = root, .entries = &entries);
    state_entries_release(&(StateEntriesCfg){.entries = &entries});
}

void test_the_list_of_a_tree_reads_back_as_it_was_saved(void)
{
    char home[PATH_MAX_LEN];
    cli_unity_folder("marks_home", home);
    TEST_ASSERT_EQUAL_INT(1, platform_environment_set("TABVLA_HOME", home));
    begun_from(home, "tree");
    TEST_ASSERT_EQUAL_UINT(0u, cli_marks_count());
    TEST_ASSERT_EQUAL_INT(1, EMBED_CALL(cli_marks.toggle, CliMarksCfg, .path = "a.c", .err_msg = &s_err_msg));
    TEST_ASSERT_EQUAL_INT(
        1, EMBED_CALL(cli_marks.toggle, CliMarksCfg, .path = "a folder/b \"c\".c", .err_msg = &s_err_msg));
    begun_from(home, "another");
    TEST_ASSERT_EQUAL_UINT(0u, cli_marks_count());
    begun_from(home, "tree");
    TEST_ASSERT_EQUAL_UINT(2u, cli_marks_count());
    mark_is(0u, "a.c");
    mark_is(1u, "a folder/b \"c\".c");
    TEST_ASSERT_EQUAL_UINT64(0ULL, s_err_msg.at);
}

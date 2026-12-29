// tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
// SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
// test_history.c: the cases of one source, named below.
// Each function of the source gets a case that shows what it does. The source:
// ui/cli/src/editor/history.c
#include "base/callback_cfg/callback_cfg.h"
#include "ui/cli/src/editor/history.c"
#include "utils/test/src/ui/cli/unit/support/cli_unity.h"

static char s_root[PATH_MAX_LEN];

static char s_home[PATH_MAX_LEN];

static char s_out[256];

static char s_error[256];

void setUp(void)
{
    cli_unity_begun();
    // tabvla's home a folder of this test's own, made empty once for the process. It holds no snapshot of an earlier
    // run
    if (s_home[0] == '\0')
    {
        cli_unity_folder("history_home", s_home);
    }
    TEST_ASSERT_TRUE(
        EMBED_CALL(query_name_internal.environment_set, QueryNameCtx, .name = "TABVLA_HOME", .value = s_home));
}

void tearDown(void)
{
}

// a.txt saved with `text` in it, as the window saves a short file: whether the history has the save
static int text_saved(const char *text)
{
    CliHistoryBefore before = {.there = 0};
    const CliHistoryFileCfg file = {.root = s_root, .path = "a.txt", .before = &before};
    const int taken = cli_history_before_taken(&file);
    EMBED_CALL(query_milliseconds_internal.pause, QueryMillisecondsCtx, .milliseconds = 8u);
    cli_unity_file(s_root, "a.txt", text);
    const int kept = taken && cli_history_short_kept(&file);
    cli_history_before_gone(&before);
    return kept;
}

static unsigned int stamps_of(unsigned long long *stamps, unsigned int capacity)
{
    return EMBED_CALL(cli_history_stamps_table.stamps, CliHistoryStampsCfg, .root = s_root, .path = "a.txt",
                      .stamps_out = stamps, .capacity = capacity);
}

// the snapshot at `stamp` read into s_out
static const char *snapshot_read(unsigned long long stamp)
{
    VerbaLinea err_msg = {s_error, EMBED_SIZEOF(s_error), 0ULL};
    VerbaLinea out = {s_out, EMBED_SIZEOF(s_out), 0ULL};
    TEST_ASSERT_TRUE(EMBED_CALL(cli_history.read, CliHistoryCfg, .root = s_root, .path = "a.txt", .at = stamp,
                                .out = &out, .err_msg = &err_msg));
    (void)mmgr_line_finish(&out);
    return s_out;
}

void test_a_files_saves_are_stored_with_the_text_before_the_first_and_read_back_oldest_first(void)
{
    unsigned long long stamps[8];
    cli_unity_folder("history_tree", s_root);
    TEST_ASSERT_EQUAL_UINT(0u, stamps_of(stamps, 8u));
    // a file that is not there yet has no text before its save
    TEST_ASSERT_FALSE(text_saved("one\n"));
    TEST_ASSERT_EQUAL_UINT(0u, stamps_of(stamps, 8u));
    TEST_ASSERT_TRUE(text_saved("two\n"));
    TEST_ASSERT_EQUAL_UINT(2u, stamps_of(stamps, 8u));
    TEST_ASSERT_TRUE(stamps[0] < stamps[1]);
    TEST_ASSERT_EQUAL_STRING("one\n", snapshot_read(stamps[0]));
    TEST_ASSERT_EQUAL_STRING("two\n", snapshot_read(stamps[1]));
    // a save that changes nothing adds none, and the older ones stay
    TEST_ASSERT_TRUE(text_saved("two\n"));
    TEST_ASSERT_EQUAL_UINT(2u, stamps_of(stamps, 8u));
    TEST_ASSERT_TRUE(text_saved("three\n"));
    TEST_ASSERT_EQUAL_UINT(3u, stamps_of(stamps, 8u));
    TEST_ASSERT_EQUAL_STRING("one\n", snapshot_read(stamps[0]));
    TEST_ASSERT_EQUAL_STRING("three\n", snapshot_read(stamps[2]));
    TEST_ASSERT_EQUAL_UINT(1u, stamps_of(stamps, 1u));
}

void test_a_whole_text_of_an_earlier_tabvla_reads_and_goes_as_newer_saves_come(void)
{
    unsigned long long stamps[128];
    char folder[PATH_MAX_LEN];
    char path[PATH_MAX_LEN];
    cli_unity_folder("history_old", s_root);
    cli_unity_file(s_root, "a.txt", "now\n");
    TEST_ASSERT_TRUE(text_saved("now and then\n"));
    TEST_ASSERT_TRUE(EMBED_CALL(executables_folder_get, HistoryCtx, .home = s_home, .root = s_root, .path = "a.txt",
                                .folder_out = folder));
    for (unsigned long long at = 1ULL; at <= 98ULL; at += 1ULL)
    {
        TEST_ASSERT_TRUE(
            EMBED_CALL(cli_snapshot_path, HistoryCtx, .folder = folder, .at = at, .path_out = path, .ending = ".txt"));
        TEST_ASSERT_TRUE(platform_file_written(path, "old\n", 4ULL));
    }
    TEST_ASSERT_EQUAL_UINT(100u, stamps_of(stamps, 128u));
    TEST_ASSERT_EQUAL_STRING("old\n", snapshot_read(1ULL));
    TEST_ASSERT_EQUAL_STRING("now\n", snapshot_read(stamps[98]));
    // the oldest whole text goes for the new save
    TEST_ASSERT_TRUE(text_saved("later\n"));
    TEST_ASSERT_EQUAL_UINT(100u, stamps_of(stamps, 128u));
    TEST_ASSERT_TRUE(stamps[0] == 2ULL);
    TEST_ASSERT_EQUAL_STRING("now\n", snapshot_read(stamps[97]));
    TEST_ASSERT_EQUAL_STRING("later\n", snapshot_read(stamps[99]));
}

void test_a_paged_save_with_no_ranges_has_its_change_from_the_two_files(void)
{
    unsigned long long stamps[4];
    char file[PATH_MAX_LEN];
    char beside[PATH_MAX_LEN];
    static CliHistorySpill s_spill;
    cli_unity_folder("history_mixed", s_root);
    cli_unity_file(s_root, "a.txt", "one\r\ntwo\n");
    cli_unity_file(s_root, "beside.txt", "one\r\nTWO\n");
    EMBED_CALL(root_internal.full, JupyterRootCtx, .root = s_root, .relative = "a.txt", .joined = file);
    EMBED_CALL(root_internal.full, JupyterRootCtx, .root = s_root, .relative = "beside.txt", .joined = beside);
    const FileSavingWrittenCfg save = {.file = file, .adjacent = beside, .before_size = 9ULL, .after_size = 9ULL};
    const CliHistoryFileCfg paged = {
        .root = s_root, .path = "a.txt", .save = &save, .spill = &s_spill, .span = &(FilePageSpan){0ULL, 0ULL, 5ULL}};
    cli_history_taken(&paged);
    TEST_ASSERT_TRUE(s_spill.begun);
    TEST_ASSERT_TRUE(cli_history_paged_kept(&paged));
    TEST_ASSERT_FALSE(s_spill.begun);
    TEST_ASSERT_TRUE(EMBED_CALL(query_from_internal.file_rename, QueryFromCtx, .from = beside, .to = file));
    TEST_ASSERT_EQUAL_UINT(2u, stamps_of(stamps, 4u));
    TEST_ASSERT_EQUAL_STRING("one\r\ntwo\n", snapshot_read(stamps[0]));
    TEST_ASSERT_FALSE(cli_history_long(&(CliHistoryFileCfg){.root = s_root, .path = "a.txt", .at = stamps[0]}));
}

void test_a_file_of_no_tree_has_no_history(void)
{
    VerbaLinea err_msg = {s_error, EMBED_SIZEOF(s_error), 0ULL};
    VerbaLinea out = {s_out, EMBED_SIZEOF(s_out), 0ULL};
    unsigned long long stamps[4];
    TEST_ASSERT_FALSE(EMBED_CALL(cli_history.read, CliHistoryCfg, .root = EMBED_NULL, .path = "a.txt", .at = 1ULL,
                                 .out = &out, .err_msg = &err_msg));
    TEST_ASSERT_EQUAL_UINT(0u, EMBED_CALL(cli_history_stamps_table.stamps, CliHistoryStampsCfg, .root = EMBED_NULL,
                                          .path = "a.txt", .stamps_out = stamps, .capacity = 4u));
    CliHistoryBefore before = {.there = 1};
    TEST_ASSERT_FALSE(
        cli_history_before_taken(&(CliHistoryFileCfg){.root = EMBED_NULL, .path = "a.txt", .before = &before}));
    TEST_ASSERT_FALSE(before.there);
}

void test_a_snapshot_no_file_has_is_refused_with_why(void)
{
    VerbaLinea err_msg = {s_error, EMBED_SIZEOF(s_error), 0ULL};
    VerbaLinea out = {s_out, EMBED_SIZEOF(s_out), 0ULL};
    cli_unity_folder("history_none", s_root);
    TEST_ASSERT_FALSE(EMBED_CALL(cli_history.read, CliHistoryCfg, .root = s_root, .path = "b.txt", .at = 1ULL,
                                 .out = &out, .err_msg = &err_msg));
    TEST_ASSERT_NOT_EQUAL(0ULL, err_msg.at);
}

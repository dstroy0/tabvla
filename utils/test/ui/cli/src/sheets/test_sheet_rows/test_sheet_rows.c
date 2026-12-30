// tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
// SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
// test_sheet_rows.c: the cases of one source, named below.
// Each function of the source gets a case that shows what it does. The source:
// ui/cli/src/sheets/sheet_rows.c
//
// The settings, the plugins and the toolchains of the reader are in a folder of the cases under build/
#include "base/system_calls/system_calls.h"
#include "includes/develop/toolchains/toolchains.h"
#include "ui/cli/src/plugins/plugins_calls.h"
#include "text/messages/messages.h"
#include "ui/cli/src/plugins/plugins_off.h"
#include "ui/cli/src/sheets/sheet_rows.h"
#include "utils/test/src/ui/cli/unit/support/cli_unity.h"

static CliSheetRows s_rows;
static CliSheetRows s_from;
static char s_home[PATH_MAX_LEN];

void setUp(void)
{
    cli_unity_begun();
    cli_unity_folder("sheet_rows_home", s_home);
    (void)EMBED_CALL(query_name_internal.environment_set, QueryNameCtx, .name = "TABVLA_HOME", .value = s_home);
    (void)EMBED_CALL(plugins_off_table.set, PluginsOffCfg, .id = "matlab", .off = 0);
}

void tearDown(void)
{
    plugins_languages_end();
    cli_unity_parsed_released();
}

// the row with the id `id`, EMBED_NULL for none
static const CliSheetRow *row_of(const char *id)
{
    const CliSheetRow *found = EMBED_NULL;
    for (unsigned int at = 0u; at < s_rows.count; at += 1u)
    {
        found = cellul.eq(&(CatenaFinitaCfg){.src = s_rows.row[at].id, .other = id, .cap = CLI_SHEET_ID})
                    ? &s_rows.row[at]
                    : found;
    }
    return found;
}

void test_each_plugin_has_a_row_with_what_it_opens(void)
{
    cli_sheet_rows_plugins(&s_rows);
    TEST_ASSERT_GREATER_OR_EQUAL_UINT(bundled_plugins_count(), s_rows.count);
    const CliSheetRow *const row = row_of("c");
    TEST_ASSERT_NOT_NULL(row);
    TEST_ASSERT_EQUAL_UINT(CLI_SHEET_MARK_ON, row->mark);
    TEST_ASSERT_EQUAL_STRING("C, C++ and CUDA", row->title);
    CLI_TEST_ASSERT_CONTAINS(".cu", row->state);
    TEST_ASSERT_EQUAL_STRING(command_line_message("sheet.with-tabvla"), row->detail);
}

void test_an_extension_that_another_plugin_opens_is_struck_until_that_one_is_off(void)
{
    cli_sheet_rows_plugins(&s_rows);
    TEST_ASSERT_EQUAL_STRING(".m", row_of("matlab")->state);
    TEST_ASSERT_EQUAL_STRING("", row_of("octave")->state);
    TEST_ASSERT_EQUAL_STRING(".m", row_of("octave")->struck);
    (void)EMBED_CALL(plugins_off_table.set, PluginsOffCfg, .id = "matlab", .off = 1);
    cli_sheet_rows_plugins(&s_rows);
    TEST_ASSERT_EQUAL_UINT(CLI_SHEET_MARK_OFF, row_of("matlab")->mark);
    TEST_ASSERT_EQUAL_STRING(".m", row_of("octave")->state);
    TEST_ASSERT_EQUAL_STRING("", row_of("octave")->struck);
}

void test_a_tool_plugin_names_the_languages_that_it_checks(void)
{
    cli_sheet_rows_plugins(&s_rows);
    CLI_TEST_ASSERT_CONTAINS("lean", row_of("lean-validate")->state);
}

void test_a_plugin_that_does_not_read_has_its_fault(void)
{
    char path[PATH_MAX_LEN];
    VerbaLinea line = {path, EMBED_SIZEOF(path), 0ULL};
    mmgr_line_put(&line, s_home);
    mmgr_line_put(&line, "/plugins/broken/plugin.json");
    (void)mmgr_line_finish(&line);
    char why[ERR_MSG_MAX_LEN];
    VerbaLinea err_msg = {why, EMBED_SIZEOF(why), 0ULL};
    TEST_ASSERT_TRUE(EMBED_CALL(path_text_err_msg_internal.home_file_ensure, PathTextErrMsgCtx, .path = path,
                                .text = "{\"id\": ", .err_msg = &err_msg));
    cli_sheet_rows_plugins(&s_rows);
    const CliSheetRow *const row = row_of("broken");
    TEST_ASSERT_NOT_NULL(row);
    TEST_ASSERT_EQUAL_UINT(CLI_SHEET_MARK_MISSING, row->mark);
    TEST_ASSERT_TRUE(row->state[0] != '\0');
    CLI_TEST_ASSERT_CONTAINS("broken", row->detail);
}

void test_each_toolchain_has_a_row_under_its_group_with_the_acts_of_its_state(void)
{
    cli_sheet_rows_toolchains(&s_rows, 0);
    TEST_ASSERT_GREATER_THAN_UINT(10u, s_rows.count);
    TEST_ASSERT_EQUAL_UINT(CLI_SHEET_ROW_GROUP, s_rows.row[0].kind);
    TEST_ASSERT_EQUAL_STRING("tabvla's own", s_rows.row[0].title);
    for (unsigned int at = 0u; at < s_rows.count; at += 1u)
    {
        const CliSheetRow *const row = &s_rows.row[at];
        if (row->kind == CLI_SHEET_ROW_GROUP)
        {
            continue;
        }
        TEST_ASSERT_TRUE_MESSAGE(row->title[0] != '\0', row->id);
        // a tool that the search found has its program, and one that it did not find can go in a folder
        const int missing = row->mark == CLI_SHEET_MARK_MISSING;
        TEST_ASSERT_EQUAL_INT_MESSAGE(missing, row->detail[0] == '\0', row->id);
        TEST_ASSERT_EQUAL_UINT_MESSAGE((row->mark == CLI_SHEET_MARK_PART) ? CLI_SHEET_ACT_PATH : CLI_SHEET_ACT_CHOOSE,
                                       row->act[0], row->id);
    }
}

void test_an_empty_group_of_the_reader_can_go(void)
{
    char why[ERR_MSG_MAX_LEN];
    VerbaLinea err_msg = {why, EMBED_SIZEOF(why), 0ULL};
    (void)EMBED_CALL(toolchains_err_msg_name.remove_group, ToolchainsErrMsgNameCfg, .name = "Mine",
                     .err_msg = &err_msg);
    TEST_ASSERT_TRUE(
        EMBED_CALL(toolchains_err_msg_name.add_group, ToolchainsErrMsgNameCfg, .name = "Mine", .err_msg = &err_msg));
    cli_sheet_rows_toolchains(&s_rows, 0);
    const CliSheetRow *const last = &s_rows.row[s_rows.count - 1u];
    TEST_ASSERT_EQUAL_UINT(CLI_SHEET_ROW_GROUP, last->kind);
    TEST_ASSERT_EQUAL_STRING("Mine", last->title);
    TEST_ASSERT_EQUAL_UINT(CLI_SHEET_ACT_GROUP_REMOVE, last->act[0]);
    TEST_ASSERT_TRUE(
        EMBED_CALL(toolchains_err_msg_name.remove_group, ToolchainsErrMsgNameCfg, .name = "Mine", .err_msg = &err_msg));
}

void test_a_version_goes_to_the_row_of_the_same_program_alone(void)
{
    static const CliSheetRow s_plain = {.kind = CLI_SHEET_ROW_ITEM,
                                        .mark = CLI_SHEET_MARK_GOOD,
                                        .id = "git",
                                        .state = "on PATH",
                                        .detail = "/usr/bin/git"};
    s_rows.count = 2u;
    s_rows.row[0] = s_plain;
    s_rows.row[1] = s_plain;
    (void)cellul.copy(&(CatenaFinitaCfg){.dst = s_rows.row[1].id, .src = "gcc", .cap = CLI_SHEET_ID});
    s_from = s_rows;
    (void)cellul.copy(&(CatenaFinitaCfg){.dst = s_from.row[0].state, .src = "on PATH, 2.54", .cap = CLI_SHEET_NOTE});
    (void)cellul.copy(&(CatenaFinitaCfg){.dst = s_from.row[1].state, .src = "on PATH, 13.2", .cap = CLI_SHEET_NOTE});
    (void)cellul.copy(&(CatenaFinitaCfg){.dst = s_from.row[1].detail, .src = "/opt/gcc", .cap = CLI_SHEET_DETAIL});
    cli_sheet_rows_versions(&s_rows, &s_from);
    TEST_ASSERT_EQUAL_STRING("on PATH, 2.54", s_rows.row[0].state);
    TEST_ASSERT_EQUAL_STRING("on PATH", s_rows.row[1].state);
}

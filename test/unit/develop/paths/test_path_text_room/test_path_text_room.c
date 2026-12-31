// tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
// SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
// test_path_text_room.c: the cases of include/tabvla/develop/paths/text_room.h, and of each function that refuses a text past
// the room that it copies the text into
#include "tabvla/develop/paths/text_room.h"
#include "base/pool/pool.h"
#include "tabvla/develop/runner/runner_calls.h"
#include "tabvla/develop/toolchains/toolchains_calls.h"
#include "text/text.h"
#include "src/cli/builds/maven_internal.h"
#include "src/cli/code/git.h"
#include "src/cli/databases/db.h"
#include "src/cli/databases/mysql.h"
#include "src/cli/databases/pg.h"
#include "src/cli/debug/recording.h"
#include "src/cli/editor/archive.h"
#include "src/cli/editor/watch_internal.h"
#include "src/cli/machine/trust.h"
#include "src/cli/plugins/plugins_calls.h"
#include "src/cli/tests/cargo_report.h"
#include "src/cli/tests/test_runs.h"
#include "src/cli/toolchains/checkers.h"
#include "src/cli/toolchains/checkers_internal.h"
#include "src/cli/toolchains/envs.h"
#include "test/support/cli/cli_unity.h"

// a root of PATH_MAX_LEN bytes and its terminator, one byte past the room of a path
static char s_long_root[PATH_MAX_LEN + 1u];

// a name of NAME_MAX_LEN bytes and its terminator, one byte past the room of a name
static char s_long_name[NAME_MAX_LEN + 1u];

static char s_error[PATH_MAX_LEN * 2u];

static VerbaLinea s_err_msg;

void setUp(void)
{
    cli_unity_begun();
    memor.set(&(MemoriaCfg){.dst = s_long_root, .val = 'a', .bytes = PATH_MAX_LEN});
    s_long_root[0] = '/';
    s_long_root[PATH_MAX_LEN] = '\0';
    memor.set(&(MemoriaCfg){.dst = s_long_name, .val = 'a', .bytes = NAME_MAX_LEN});
    s_long_name[NAME_MAX_LEN] = '\0';
    s_err_msg = (VerbaLinea){s_error, EMBED_SIZEOF(s_error), 0ULL};
}

void tearDown(void)
{
}

void test_a_text_that_fills_its_room_goes_in_whole(void)
{
    char out[8];
    TEST_ASSERT_TRUE(text_room_fits("1234567", EMBED_SIZEOF(out)));
    TEST_ASSERT_TRUE(text_room_copy(out, EMBED_SIZEOF(out), "1234567"));
    TEST_ASSERT_EQUAL_STRING("1234567", out);
    TEST_ASSERT_TRUE(text_room_copy(out, EMBED_SIZEOF(out), ""));
    TEST_ASSERT_EQUAL_STRING("", out);
}

void test_a_text_past_its_room_is_refused_and_never_cut(void)
{
    char out[9] = "kept....";
    TEST_ASSERT_FALSE(text_room_fits("12345678", 8u));
    TEST_ASSERT_FALSE(text_room_copy(out, 8u, "12345678"));
    TEST_ASSERT_EQUAL_STRING("", out);
    TEST_ASSERT_EQUAL_CHAR('.', out[7]);
}

void test_maven_runs_from_the_path_for_a_folder_past_the_room(void)
{
    char out[PATH_MAX_LEN];
    cli_maven_program(&(CliMavenOutCtx){.out_capacity = out, .root = "/", .folder = s_long_root});
    TEST_ASSERT_EQUAL_STRING("mvn", out);
}

void test_a_root_past_the_room_has_no_repository(void)
{
    static CliRepositories s_repositories;
    cli_git_repositories(&(CliGitRootFoundRepositoriesCfg){.root = s_long_root,
                                                           .found_repositories_pointer = &s_repositories});
    TEST_ASSERT_EQUAL_UINT(0u, s_repositories.count);
}

static void changes_taken(const CliWatchBatchCfg *args)
{
    (void)args;
}

void test_the_watch_gathers_no_change_of_a_root_past_the_room(void)
{
    const char *const paths[1] = {"a.txt"};
    const unsigned int types[1] = {0u};
    TEST_ASSERT_FALSE(cli_watch_gathered_get(&(CliWatchPathsCtx){
        .root = s_long_root, .paths = paths, .types = types, .count = 1u, .take = changes_taken}));
}

void test_the_trust_blocks_a_tree_past_the_room(void)
{
    CliTrustCode code = {EMBED_NULL, 0ULL, 0u};
    TEST_ASSERT_FALSE(cli_trust_own_code(&(CliTrustTreeCodeCfg){.tree = s_long_root, .code = &code}));
    TEST_ASSERT_EQUAL_UINT(0u, code.count);
    const char *words[2] = {"", ""};
    TEST_ASSERT_TRUE(cli_trust_block(&(CliTrustTreeWordsCfg){.tree = s_long_root}));
    TEST_ASSERT_EQUAL_UINT(2u, cli_trust_git_words(&(CliTrustTreeWordsCfg){.tree = s_long_root, .words = words}));
    TEST_ASSERT_EQUAL_STRING("core.fsmonitor=false", words[1]);
}

void test_no_tree_is_open_after_a_root_past_the_room(void)
{
    char tree[PATH_MAX_LEN];
    plugins_set_tree(&(PluginsRootCfg){.root = "/tree"});
    TEST_ASSERT_TRUE(plugins_tree(&(PluginsTreeCfg){.tree_out = tree}));
    plugins_set_tree(&(PluginsRootCfg){.root = s_long_root});
    TEST_ASSERT_FALSE(plugins_tree(&(PluginsTreeCfg){.tree_out = tree}));
    static char s_folders[2][PATH_MAX_LEN];
    toolchains_set_tree(&(ToolchainsRootCfg){.root = s_long_root});
    TEST_ASSERT_EQUAL_UINT(0u, toolchains_tree_tools(&(ToolchainsCountCfg){.folders = s_folders, .capacity = 2u}));
}

void test_a_package_past_the_room_has_no_workspace(void)
{
    char workspace[PATH_MAX_LEN];
    cli_cargo_workspace_get(
        &(CliCargoReportCfg){.root = "/", .package = s_long_root, .workspace = workspace});
    TEST_ASSERT_EQUAL_STRING("", workspace);
}

void test_no_test_runs_in_a_root_past_the_room(void)
{
    const char *const supplied[1] = {"tests/test_a.py"};
    unsigned long long number = 0ULL;
    TEST_ASSERT_FALSE(cli_test_runs_start(&(CliTestRunsRootCfg){
        .root = s_long_root, .supplied = supplied, .count = 1u, .number = &number, .err_msg = &s_err_msg}));
    mmgr_line_finish(&s_err_msg);
    TEST_ASSERT_NOT_NULL(cellul.find(&(CatenaFinitaCfg){
        .src = s_error, .cap = EMBED_SIZEOF(s_error), .other = "its path is too long", .other_cap = 32u}));
}

void test_a_name_past_the_room_names_no_checker(void)
{
    char id[NAME_MAX_LEN];
    TEST_ASSERT_FALSE(cli_checkers_by_name(&(CliCheckersNameCfg){.name = s_long_name, .id_out = id}));
}

void test_a_file_past_the_room_has_no_place_among_the_findings(void)
{
    static CliFindings s_findings;
    s_findings.files = 0u;
    TEST_ASSERT_EQUAL_UINT(
        CLI_CHECK_FILES,
        cli_checkers_file(&(CliCheckersPathCtx){.findings = &s_findings, .path = s_long_root, .first = 1}));
    TEST_ASSERT_EQUAL_UINT(0u, s_findings.files);
}

void test_an_environment_of_a_root_past_the_room_is_refused(void)
{
    static TreeEnvironment s_environment;
    TEST_ASSERT_FALSE(cli_envs_resolve(&(CliEnvsRootCfg){
        .root = s_long_root, .type = "venv", .place = "", .environment = &s_environment, .err_msg = &s_err_msg}));
    mmgr_line_finish(&s_err_msg);
    TEST_ASSERT_NOT_EQUAL(0ULL, s_err_msg.at);
}

void test_a_folder_past_the_room_has_the_empty_key(void)
{
    char key[PATH_MAX_LEN];
    toolchains_key_get(&(ToolchainsDirKeyCfg){.dir = s_long_root, .key = key});
    TEST_ASSERT_EQUAL_STRING("", key);
}

void test_a_command_whose_folder_is_past_the_room_is_full(void)
{
    static Command s_command;
    runner_command_begin(&(RunnerCfg){.command = &s_command, .program = "git"});
    runner_command_folder(&(RunnerCommandFolderCfg){.command = &s_command, .folder = "/tree"});
    TEST_ASSERT_TRUE(s_command.has_folder);
    TEST_ASSERT_FALSE(s_command.words.full);
    runner_command_folder(&(RunnerCommandFolderCfg){.command = &s_command, .folder = s_long_root});
    TEST_ASSERT_FALSE(s_command.has_folder);
    TEST_ASSERT_TRUE(s_command.words.full);
}

void test_a_database_opens_with_no_root_or_setting_past_the_room(void)
{
    static CliDbConnection s_connection;
    static CliDbFailure s_failure;
    TEST_ASSERT_NULL(cli_db_connect(&(CliDbRootCfg){
        .root = s_long_root, .config = &s_connection, .password = "", .failure = &s_failure}));
    TEST_ASSERT_NOT_NULL(cellul.find(&(CatenaFinitaCfg){.src = s_failure.message,
                                                        .cap = EMBED_SIZEOF(s_failure.message),
                                                        .other = "aaaa",
                                                        .other_cap = 8u}));
    const char *const settings[3][3] = {
        {s_long_name, "root", ""}, {"127.0.0.1", s_long_name, ""}, {"127.0.0.1", "root", s_long_name}};
    const char *const required[3] = {"a connection's host is longer than impero holds",
                                     "a connection's user is longer than impero holds",
                                     "a connection's password is longer than impero holds"};
    for (unsigned int at = 0u; at < 3u; at += 1u)
    {
        TEST_ASSERT_NULL(cli_mysql_connect(&(CliMysqlHostCfg){.host = settings[at][0],
                                                              .port = 1u,
                                                              .user = settings[at][1],
                                                              .password = settings[at][2],
                                                              .database = "",
                                                              .wait = 1ULL,
                                                              .failure = &s_failure}));
        TEST_ASSERT_EQUAL_STRING(required[at], s_failure.message);
    }
    TEST_ASSERT_NULL(cli_pg_connect(&(CliPgHostCfg){.host = s_long_name,
                                                    .port = 1u,
                                                    .user = "postgres",
                                                    .password = "",
                                                    .database = "",
                                                    .wait = 1ULL,
                                                    .failure = &s_failure}));
    TEST_ASSERT_EQUAL_STRING(required[0], s_failure.message);
}

void test_no_recording_begins_in_a_root_past_the_room(void)
{
    TEST_ASSERT_NULL(cli_recording_begin(&(CliRecordingCfg){.root = s_long_root}));
}

void test_a_path_past_the_room_is_no_archive(void)
{
    static CliChildren s_found;
    TEST_ASSERT_FALSE(cli_archive_list(
        &(CliArchiveErrMsgRootCfg){.root = "/", .path = s_long_root, .found = &s_found, .err_msg = &s_err_msg}));
    mmgr_line_finish(&s_err_msg);
    TEST_ASSERT_NOT_EQUAL(0ULL, s_err_msg.at);
}

// tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
// SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
// test_settings.c: the cases of one source, named below.
// Each function of the source gets a case that shows what it does. The source:
// deps/export/includes/program/machine/settings.c
//
// Its cases come from the first suite test_settings_chain.
//
// test_settings_chain.c: the settings of a tree follow the chain of `takes`, and the file that a file takes comes
// first. Each is a problem: a repeat in the chain, a file not found, a file that is not an object, and a bad
// `takes`
#include "program/machine/settings.h"
#include "utils/test/src/ui/cli/unit/support/cli_unity.h"

static char s_root[PATH_MAX_LEN];

static MachineChain s_chain;

// the tree's chain read into s_chain, the one before given back
static void chain_read(void)
{
    EMBED_CALL(settings_path_table.tree, SettingsPathCfg, .root = s_root, .chain = &s_chain);
}

void setUp(void)
{
    cli_unity_begun();
    char settings[PATH_MAX_LEN];
    cli_unity_folder("settings_chain", s_root);
    EMBED_CALL(root_internal.full, JupyterRootCtx, .root = s_root, .relative = ".tabvla", .joined = settings);
    TEST_ASSERT_TRUE(EMBED_CALL(query_folder_context_internal.folder_init, QueryFolderContextCtx, .folder = settings));
}

void tearDown(void)
{
    g_platform_guard->buf_release(s_chain.json.node, mmgr_owner_of_buf(platform_pool_series(), s_chain.json.node));
    EMBED_CALL(json_tree_node_node.json_begin, JsonTreeNodeNodeCfg, .json = (&s_chain.json),
               .node_json_node_pointer = EMBED_NULL, .nodes_max = 0u, .text_out = EMBED_NULL, .text_max = 0ULL);
    s_chain.files = 0u;
    s_chain.problems = 0u;
}

void test_a_chain_follows_each_file_taken_the_one_taken_first(void)
{
    cli_unity_file(s_root, ".tabvla/settings.json", "{\"takes\": \"base.json\", \"a\": 1}");
    cli_unity_file(s_root, ".tabvla/base.json", "{\"takes\": \"deeper.json\", \"b\": 2}");
    cli_unity_file(s_root, ".tabvla/deeper.json", "{\"c\": 3}");
    chain_read();
    TEST_ASSERT_EQUAL_UINT(3u, s_chain.files);
    TEST_ASSERT_EQUAL_UINT(0u, s_chain.problems);
    CLI_TEST_ASSERT_CONTAINS("deeper.json", s_chain.file[0]);
    CLI_TEST_ASSERT_CONTAINS("base.json", s_chain.file[1]);
    CLI_TEST_ASSERT_CONTAINS("settings.json", s_chain.file[2]);
}

void test_a_file_taken_twice_is_read_once_and_a_problem(void)
{
    cli_unity_file(s_root, ".tabvla/settings.json", "{\"takes\": \"base.json\"}");
    cli_unity_file(s_root, ".tabvla/base.json", "{\"takes\": \"settings.json\"}");
    chain_read();
    TEST_ASSERT_EQUAL_UINT(2u, s_chain.files);
    TEST_ASSERT_EQUAL_UINT(1u, s_chain.problems);
    CLI_TEST_ASSERT_CONTAINS("is included twice in one chain", s_chain.problem[0]);
}

void test_a_file_taken_that_is_not_there_is_a_problem(void)
{
    cli_unity_file(s_root, ".tabvla/settings.json", "{\"takes\": \"gone.json\"}");
    chain_read();
    TEST_ASSERT_EQUAL_UINT(1u, s_chain.files);
    TEST_ASSERT_EQUAL_UINT(1u, s_chain.problems);
    CLI_TEST_ASSERT_CONTAINS("gone.json: file not found", s_chain.problem[0]);
}

void test_a_file_that_is_no_object_and_a_takes_that_is_no_path_are_problems(void)
{
    cli_unity_file(s_root, ".tabvla/settings.json", "{\"takes\": \"list.json\"}");
    cli_unity_file(s_root, ".tabvla/list.json", "[1, 2]");
    chain_read();
    TEST_ASSERT_EQUAL_UINT(1u, s_chain.files);
    TEST_ASSERT_EQUAL_UINT(1u, s_chain.problems);
    CLI_TEST_ASSERT_CONTAINS("is not an object of settings", s_chain.problem[0]);
    g_platform_guard->buf_release(s_chain.json.node, mmgr_owner_of_buf(platform_pool_series(), s_chain.json.node));
    EMBED_CALL(json_tree_node_node.json_begin, JsonTreeNodeNodeCfg, .json = (&s_chain.json),
               .node_json_node_pointer = EMBED_NULL, .nodes_max = 0u, .text_out = EMBED_NULL, .text_max = 0ULL);
    s_chain.files = 0u;
    s_chain.problems = 0u;
    cli_unity_file(s_root, ".tabvla/settings.json", "{\"takes\": 3}");
    chain_read();
    TEST_ASSERT_EQUAL_UINT(1u, s_chain.files);
    TEST_ASSERT_EQUAL_UINT(1u, s_chain.problems);
    CLI_TEST_ASSERT_CONTAINS("`takes` must be the path of a file", s_chain.problem[0]);
}

void test_a_tree_with_no_settings_has_an_empty_chain_and_no_problem(void)
{
    chain_read();
    TEST_ASSERT_EQUAL_UINT(0u, s_chain.files);
    TEST_ASSERT_EQUAL_UINT(0u, s_chain.problems);
}

void test_a_settings_files_own_keys_are_no_settings(void)
{
    TEST_ASSERT_NOT_NULL(settings_system());
    TEST_ASSERT_TRUE(EMBED_CALL(settings_key.is_file_key, SettingsKeyCfg, .key = "takes"));
    TEST_ASSERT_TRUE(EMBED_CALL(settings_key.is_file_key, SettingsKeyCfg, .key = "machine"));
    TEST_ASSERT_TRUE(EMBED_CALL(settings_key.is_file_key, SettingsKeyCfg, .key = settings_system()));
    TEST_ASSERT_FALSE(EMBED_CALL(settings_key.is_file_key, SettingsKeyCfg, .key = "editor.fontSize"));
}

// the path of the settings file of the case's tree, from its top folder
static const char *tree_file(void)
{
    static char s_path[PATH_MAX_LEN];
    TEST_ASSERT_TRUE(settings_tree_file(&(SettingsPathCfg){.root = s_root, .path_out = s_path}));
    return s_path + CLI_UNITY_LENGTH(s_root) + 1u;
}

void test_a_tree_with_the_settings_of_the_second_name_alone_reads_them(void)
{
    char also[PATH_MAX_LEN];
    EMBED_CALL(root_internal.full, JupyterRootCtx, .root = s_root, .relative = "." PROGRAM_NAME_ALSO, .joined = also);
    TEST_ASSERT_TRUE(EMBED_CALL(query_folder_context_internal.folder_init, QueryFolderContextCtx, .folder = also));
    // a tree with none of the two gets the first
    TEST_ASSERT_EQUAL_STRING(SETTINGS_TREE, tree_file());
    cli_unity_file(s_root, SETTINGS_TREE_ALSO, "{\"a\": 1}");
    TEST_ASSERT_EQUAL_STRING(SETTINGS_TREE_ALSO, tree_file());
    chain_read();
    TEST_ASSERT_EQUAL_UINT(1u, s_chain.files);
    // the first is in force where the tree has both
    cli_unity_file(s_root, SETTINGS_TREE, "{\"a\": 2}");
    TEST_ASSERT_EQUAL_STRING(SETTINGS_TREE, tree_file());
}

void test_a_setting_of_the_environment_reads_under_the_second_front(void)
{
    char value[NAME_MAX_LEN];
    const QueryNameValueCtx read = {
        .name = PROGRAM_SETTING "_NAMES_CASE", .value_out = value, .capacity = EMBED_SIZEOF(value)};
    TEST_ASSERT_FALSE(query_name_value_internal.environment_read(&read));
    (void)EMBED_CALL(query_name_internal.environment_set, QueryNameCtx, .name = PROGRAM_SETTING_ALSO "_NAMES_CASE",
                     .value = "second");
    TEST_ASSERT_TRUE(query_name_value_internal.environment_read(&read));
    TEST_ASSERT_EQUAL_STRING("second", value);
    (void)EMBED_CALL(query_name_internal.environment_set, QueryNameCtx, .name = PROGRAM_SETTING "_NAMES_CASE",
                     .value = "first");
    TEST_ASSERT_TRUE(query_name_value_internal.environment_read(&read));
    TEST_ASSERT_EQUAL_STRING("first", value);
    (void)EMBED_CALL(query_name_internal.environment_set, QueryNameCtx, .name = PROGRAM_SETTING "_NAMES_CASE",
                     .value = "");
    (void)EMBED_CALL(query_name_internal.environment_set, QueryNameCtx, .name = PROGRAM_SETTING_ALSO "_NAMES_CASE",
                     .value = "");
}

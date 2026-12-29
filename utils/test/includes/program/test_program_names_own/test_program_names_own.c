// tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
// SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
// test_program_names_own.c: the cases of one source, named below.
// Each function of the source gets a case that shows what it does. The source:
// includes/program/program_names_own.h
//
// tabvla has a second name. The settings of a tree and the variables of the environment read under it, where the first
// name has none
#include "program/machine/settings.h"
#include "program/program_names.h"
#include "utils/test/support/suite.h"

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
    cli_unity_folder("program_names", s_root);
    EMBED_CALL(root_internal.full, JupyterRootCtx, .root = s_root, .relative = "." PROGRAM_NAME, .joined = settings);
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

// tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
// SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
// test_plugins_off.c: the cases of one source, named below.
// Each function of the source gets a case that shows what it does. The source:
// ui/cli/src/plugins/plugins_off.c
//
// The settings of the cases are in a folder of their own under build/
#include "base/system_calls/system_calls.h"
#include "ui/cli/src/plugins/plugins_calls.h"
#include "ui/cli/src/plugins/plugins_off.h"
#include "utils/test/src/ui/cli/unit/support/cli_unity.h"

void setUp(void)
{
    cli_unity_begun();
    char home[PATH_MAX_LEN];
    cli_unity_folder("plugins_off_home", home);
    (void)EMBED_CALL(query_name_internal.environment_set, QueryNameCtx, .name = "TABVLA_HOME", .value = home);
    (void)EMBED_CALL(plugins_off_table.set, PluginsOffCfg, .id = "matlab", .off = 0);
    (void)EMBED_CALL(plugins_off_table.set, PluginsOffCfg, .id = "octave", .off = 0);
}

void tearDown(void)
{
    plugins_languages_end();
    cli_unity_parsed_released();
}

// the language that a file with the ending `.m` opens as, into `id`: 1, or 0 where none opens it
static int language_of_m(char id[NAME_MAX_LEN])
{
    return EMBED_CALL(plugins_languages_path.language_for, PluginsLanguagesPathCfg, .path = "a.m", .id_out = id);
}

// 1 where the settings have the plugin off
static int is_off(const char *id)
{
    StateEntries entries = plugins_off_alloc();
    const int off = EMBED_CALL(plugins_off_table.is, PluginsOffCfg, .entries = &entries, .id = id);
    plugins_off_release(&entries);
    return off;
}

void test_a_plugin_is_on_until_the_reader_turns_it_off_and_on_again_after(void)
{
    TEST_ASSERT_FALSE(is_off("matlab"));
    TEST_ASSERT_TRUE(EMBED_CALL(plugins_off_table.set, PluginsOffCfg, .id = "matlab", .off = 1));
    TEST_ASSERT_TRUE(is_off("matlab"));
    TEST_ASSERT_FALSE(is_off("octave"));
    TEST_ASSERT_TRUE(EMBED_CALL(plugins_off_table.set, PluginsOffCfg, .id = "matlab", .off = 0));
    TEST_ASSERT_FALSE(is_off("matlab"));
}

void test_an_extension_of_a_plugin_that_is_off_goes_to_the_next_that_names_it(void)
{
    char id[NAME_MAX_LEN];
    TEST_ASSERT_TRUE(language_of_m(id));
    TEST_ASSERT_EQUAL_STRING("matlab", id);
    (void)EMBED_CALL(plugins_off_table.set, PluginsOffCfg, .id = "matlab", .off = 1);
    TEST_ASSERT_TRUE(language_of_m(id));
    TEST_ASSERT_EQUAL_STRING("octave", id);
    (void)EMBED_CALL(plugins_off_table.set, PluginsOffCfg, .id = "octave", .off = 1);
    TEST_ASSERT_FALSE(language_of_m(id));
}

void test_a_plugin_that_is_not_there_is_refused(void)
{
    TEST_ASSERT_FALSE(EMBED_CALL(plugins_off_table.set, PluginsOffCfg, .id = "no-such-plugin", .off = 1));
    TEST_ASSERT_FALSE(is_off("no-such-plugin"));
}

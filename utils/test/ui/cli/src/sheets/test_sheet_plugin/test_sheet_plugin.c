// tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
// SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
// test_sheet_plugin.c: the cases of one source, named below.
// Each function of the source gets a case that shows what it does. The source:
// ui/cli/src/sheets/sheet_plugin.c
//
// The settings of the cases are in a folder of their own under build/, and each plugin that a case writes goes there
#include "base/system_calls/system_calls.h"
#include "ui/cli/src/editor/document_calls.h"
#include "ui/cli/src/sheets/sheet_plugin.h"
#include "utils/test/src/ui/cli/unit/support/cli_unity.h"

static CliSheet s_form;
static char s_why[ERR_MSG_MAX_LEN];
static VerbaLinea s_why_line = {s_why, EMBED_SIZEOF(s_why), 0ULL};
static char s_text[1u << 16u];
static char s_home[PATH_MAX_LEN];

static void filled(unsigned int field, const char *text)
{
    VerbaLinea line = {s_form.field[field].text, PATH_MAX_LEN, 0ULL};
    mmgr_line_put(&line, text);
    s_form.field[field].length = mmgr_line_finish(&line);
    s_form.field[field].text[s_form.field[field].length] = '\0';
}

void setUp(void)
{
    cli_unity_begun();
    cli_unity_folder("sheet_plugin_home", s_home);
    (void)EMBED_CALL(query_name_internal.environment_set, QueryNameCtx, .name = "TABVLA_HOME", .value = s_home);
    memor.set(&(MemoriaCfg){.dst = &s_form, .val = 0, .bytes = EMBED_SIZEOF(s_form)});
    s_why_line.at = 0ULL;
    s_why[0] = '\0';
    filled(CLI_SHEET_PLUGIN_NAME, "Quill");
    filled(CLI_SHEET_PLUGIN_EXTENSIONS, "quill, ql");
    filled(CLI_SHEET_PLUGIN_LINE, "//");
    filled(CLI_SHEET_PLUGIN_KEYWORDS, "let, if");
}

void tearDown(void)
{
    cli_sheet_plugin_ended();
    plugins_languages_end();
    cli_unity_parsed_released();
}

// the text of the preview under `key`, all of its `lines`
static const char *shown(const char *key, unsigned long long lines)
{
    VerbaLinea line = {s_text, EMBED_SIZEOF(s_text), 0ULL};
    char state[64];
    TEST_ASSERT_TRUE(EMBED_CALL(document_key.lines_read, DocumentKeyCfg, .key = key, .first = 0ULL,
                                .last = lines - 1ULL, .state = state, .capacity = EMBED_SIZEOF(state), .out = &line));
    s_text[mmgr_line_finish(&line)] = '\0';
    return s_text;
}

// the name of the run `run` of the line `line` of the sample, walked first
static const char *run_name(unsigned long long line, unsigned int run)
{
    static char s_name[NAME_MAX_LEN];
    unsigned int column = 0u;
    unsigned int name = 0u;
    (void)EMBED_CALL(document_runs.runs_walk, DocumentRunsCfg, .key = CLI_SHEET_SAMPLE_KEY, .number = &line,
                     .count = 1ULL);
    TEST_ASSERT_TRUE(EMBED_CALL(document_line_run_table.read, DocumentLineRunCfg, .key = CLI_SHEET_SAMPLE_KEY,
                                .line = line, .run = run, .column = &column, .name = &name));
    VerbaLinea out = {s_name, EMBED_SIZEOF(s_name), 0ULL};
    TEST_ASSERT_TRUE(
        EMBED_CALL(document_names.read, DocumentNamesCfg, .key = CLI_SHEET_SAMPLE_KEY, .name = name, .out = &out));
    s_name[mmgr_line_finish(&out)] = '\0';
    return s_name;
}

static unsigned int s_colors_seen;

static void color_seen(const PluginColorCfg *args)
{
    (void)args->context;
    s_colors_seen += (cellul.eq(&(CatenaFinitaCfg){.src = args->name, .other = "keyword", .cap = 32ULL}) &&
                      cellul.eq(&(CatenaFinitaCfg){.src = args->value, .other = "#a48cffff", .cap = 32ULL}))
                         ? 100u
                         : 1u;
}

void test_the_preview_has_the_sample_and_the_plugin_json_of_the_fields(void)
{
    TEST_ASSERT_TRUE_MESSAGE(cli_sheet_plugin_read(&s_form, &s_why_line), s_why);
    CLI_TEST_ASSERT_CONTAINS("let Type name = 42;", shown(CLI_SHEET_SAMPLE_KEY, s_form.sample_lines));
    const char *const text = shown(CLI_SHEET_PLUGIN_KEY, s_form.text_lines);
    CLI_TEST_ASSERT_CONTAINS("\"id\": \"quill\"", text);
    CLI_TEST_ASSERT_CONTAINS("\"extensions\": [\"quill\",\"ql\"]", text);
    TEST_ASSERT_EQUAL_UINT(1u, s_form.drafts);
}

void test_the_sample_has_the_colors_of_the_plugin_as_the_fields_give_it(void)
{
    TEST_ASSERT_TRUE_MESSAGE(cli_sheet_plugin_read(&s_form, &s_why_line), s_why);
    TEST_ASSERT_EQUAL_STRING("comment", run_name(0ULL, 0u));
    TEST_ASSERT_EQUAL_STRING("keyword", run_name(1ULL, 0u));
    // another word for the comment changes the grammar under the same key, and the sample follows it
    filled(CLI_SHEET_PLUGIN_LINE, "");
    filled(CLI_SHEET_PLUGIN_KEYWORDS, "");
    TEST_ASSERT_TRUE_MESSAGE(cli_sheet_plugin_read(&s_form, &s_why_line), s_why);
    TEST_ASSERT_EQUAL_STRING("identifier", run_name(0ULL, 0u));
}

void test_the_colors_of_the_preview_are_those_of_its_palette(void)
{
    TEST_ASSERT_TRUE_MESSAGE(cli_sheet_plugin_read(&s_form, &s_why_line), s_why);
    s_colors_seen = 0u;
    cli_sheet_plugin_colors(color_seen, EMBED_NULL);
    TEST_ASSERT_EQUAL_UINT(108u, s_colors_seen);
}

void test_a_block_comment_needs_both_of_its_parts(void)
{
    filled(CLI_SHEET_PLUGIN_OPENS, "/*");
    TEST_ASSERT_TRUE_MESSAGE(cli_sheet_plugin_read(&s_form, &s_why_line), s_why);
    CLI_TEST_ASSERT_NOT_CONTAINS("\"block\"", shown(CLI_SHEET_PLUGIN_KEY, s_form.text_lines));
    filled(CLI_SHEET_PLUGIN_CLOSES, "*/");
    TEST_ASSERT_TRUE_MESSAGE(cli_sheet_plugin_read(&s_form, &s_why_line), s_why);
    CLI_TEST_ASSERT_CONTAINS("\"block\":[\"/*\",\"*/\"]", shown(CLI_SHEET_PLUGIN_KEY, s_form.text_lines));
}

void test_a_form_with_no_name_or_no_plugin_to_start_from_says_why(void)
{
    filled(CLI_SHEET_PLUGIN_NAME, "");
    TEST_ASSERT_FALSE(cli_sheet_plugin_read(&s_form, &s_why_line));
    (void)mmgr_line_finish(&s_why_line);
    CLI_TEST_ASSERT_CONTAINS("needs a name", s_why);
    s_why_line.at = 0ULL;
    filled(CLI_SHEET_PLUGIN_NAME, "Quill");
    filled(CLI_SHEET_PLUGIN_FROM, "nothing-here");
    TEST_ASSERT_FALSE(cli_sheet_plugin_read(&s_form, &s_why_line));
    (void)mmgr_line_finish(&s_why_line);
    CLI_TEST_ASSERT_CONTAINS("nothing-here", s_why);
    TEST_ASSERT_EQUAL_UINT(0u, s_form.drafts);
}

void test_a_form_that_starts_from_a_plugin_has_its_grammar_and_its_palette(void)
{
    filled(CLI_SHEET_PLUGIN_FROM, "python");
    TEST_ASSERT_TRUE_MESSAGE(cli_sheet_plugin_read(&s_form, &s_why_line), s_why);
    const char *const text = shown(CLI_SHEET_PLUGIN_KEY, s_form.text_lines);
    CLI_TEST_ASSERT_CONTAINS("\"id\": \"quill\"", text);
    CLI_TEST_ASSERT_CONTAINS("\"palette\"", text);
    s_colors_seen = 0u;
    cli_sheet_plugin_colors(color_seen, EMBED_NULL);
    TEST_ASSERT_GREATER_OR_EQUAL_UINT(100u, s_colors_seen);
}

void test_create_writes_the_plugin_with_its_sample_and_asks_before_it_writes_over_one(void)
{
    char folder[PATH_MAX_LEN];
    char file[PATH_MAX_LEN];
    s_form.replace = 1;
    TEST_ASSERT_TRUE_MESSAGE(cli_sheet_plugin_created(&s_form, folder, &s_why_line), s_why);
    CLI_TEST_ASSERT_CONTAINS("quill", folder);
    static const char *const s_files[2] = {"/plugin.json", "/sample.quill"};
    for (unsigned int at = 0u; at < 2u; at += 1u)
    {
        VerbaLinea path = {file, EMBED_SIZEOF(file), 0ULL};
        mmgr_line_put(&path, folder);
        mmgr_line_put(&path, s_files[at]);
        TEST_ASSERT_NOT_EQUAL_UINT64(0ULL, mmgr_line_finish(&path));
        TEST_ASSERT_TRUE_MESSAGE(EMBED_CALL(query_path_seconds_internal.is_file, QueryPathSecondsCtx, .path = file),
                                 file);
    }
    s_form.replace = 0;
    TEST_ASSERT_FALSE(cli_sheet_plugin_created(&s_form, folder, &s_why_line));
    (void)mmgr_line_finish(&s_why_line);
    CLI_TEST_ASSERT_CONTAINS("quill is there already", s_why);
}

void test_the_plugin_to_start_from_steps_through_the_ids_both_ways(void)
{
    char first[NAME_MAX_LEN];
    char second[NAME_MAX_LEN];
    char back[NAME_MAX_LEN];
    cli_sheet_plugin_next("", 1, first);
    TEST_ASSERT_NOT_EQUAL_UINT64(0ULL, CLI_UNITY_LENGTH(first));
    cli_sheet_plugin_next(first, 1, second);
    TEST_ASSERT_NOT_EQUAL_UINT64(0ULL, CLI_UNITY_LENGTH(second));
    cli_sheet_plugin_next(second, -1, back);
    TEST_ASSERT_EQUAL_STRING(first, back);
    cli_sheet_plugin_next(first, -1, back);
    TEST_ASSERT_EQUAL_STRING("", back);
    // the last id has none after it
    cli_sheet_plugin_next("", -1, back);
    cli_sheet_plugin_next(back, 1, second);
    TEST_ASSERT_EQUAL_STRING("", second);
}

void test_the_texts_of_the_preview_go_as_the_form_ends(void)
{
    TEST_ASSERT_TRUE_MESSAGE(cli_sheet_plugin_read(&s_form, &s_why_line), s_why);
    cli_sheet_plugin_ended();
    EditorShape shape = {0ULL, 0ULL};
    TEST_ASSERT_FALSE(EMBED_CALL(document_text.shape, DocumentTextCfg, .key = CLI_SHEET_SAMPLE_KEY, .shape = &shape));
    TEST_ASSERT_FALSE(EMBED_CALL(document_text.shape, DocumentTextCfg, .key = CLI_SHEET_PLUGIN_KEY, .shape = &shape));
}

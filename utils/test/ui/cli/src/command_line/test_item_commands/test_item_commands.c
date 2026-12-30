// tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
// SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
// test_item_commands.c: the cases of one source, named below.
// Each function of the source gets a case that shows what it does. The source:
// ui/cli/src/command_line/item_commands.c
//
// The menus and the commands of the view are the tree's own. The start of a command in the terminal is a stand-in. The
// question for words, the save, the format, the panes, the jobs and the view on display are stand-ins too
#include "base/system_calls/command_line_base.h"
#include "base/system_calls/system_calls.h"
#include "includes/develop/editor/view.h"
#include "includes/develop/runner/job_runs.h"
#include "ui/cli/src/command_line/command_line_entry.h"
#include "ui/cli/src/command_line/command_job.h"
#include "ui/cli/src/command_line/item_commands.h"
#include "ui/cli/src/command_line/job_commands.h"
#include "ui/cli/src/command_line/save_commands.h"
#include "utils/test/src/ui/cli/unit/support/cli_unity.h"

// ---- the stand-ins ----

static char s_notice[ERR_MSG_MAX_LEN];
static int s_starts;
static unsigned int s_count;
// what the parts did, each a word after a space, and the first word that the terminal took
static char s_calls[256];
static char s_word[PATH_MAX_LEN];

static void called(const char *name, const char *word)
{
    VerbaLinea line = {s_calls, EMBED_SIZEOF(s_calls), CLI_UNITY_LENGTH(s_calls)};
    mmgr_line_ch(&line, ' ');
    mmgr_line_put(&line, name);
    mmgr_line_put(&line, word);
    (void)mmgr_line_finish(&line);
}

static void notice_given(const NoticesCfg *args)
{
    VerbaLinea line = {s_notice, EMBED_SIZEOF(s_notice), 0ULL};
    mmgr_line_put(&line, args->text);
    (void)mmgr_line_finish(&line);
}

static int start_given(const CliCommandJobCfg *args)
{
    s_count = args->count;
    called("terminal-", args->name);
    if (args->count != 0u)
    {
        (void)cellul.copy(&(CatenaFinitaCfg){.dst = s_word, .src = args->words[0], .cap = EMBED_SIZEOF(s_word)});
    }
    mmgr_line_put(args->err_msg, s_starts ? "" : "no tab is free");
    return s_starts;
}

static const struct
{
    int (*is)(const CliCommandJobCfg *args);
    int (*start)(const CliCommandJobCfg *args);
} s_test_job = {cli_command_job_is, start_given};

static int ask_given(const CliViewCommandsCfg *args)
{
    called("ask-", args->name);
    return 1;
}

static const struct
{
    int (*ask)(const CliViewCommandsCfg *args);
} s_test_view = {ask_given};

static int pane_given(const char *tool, unsigned int pane)
{
    called((pane == CLI_VIEW_PANE_KEYS) ? "keys-" : "pane-", tool);
    return 1;
}

static int save_given(int rested)
{
    called(rested ? "save-rested" : "save-all", "");
    return 1;
}

static int format_given(void)
{
    called("format", "");
    return 1;
}

// the job chosen in the Run pane, empty for none, and the job that a command started
static const char *s_chosen;

static const char *chosen_given(const JobRunsRunCfg *args)
{
    (void)args;
    return s_chosen;
}

static const struct
{
    const char *(*chosen)(const JobRunsRunCfg *args);
} s_test_runs = {chosen_given};

static int job_given(const CliViewCommandsCfg *args)
{
    called(args->name, "");
    called("", args->words[0]);
    *args->ran_out = 1;
    return 1;
}

// the path of the file on display, EMBED_NULL where no view is on display
static const char *s_displayed;

static int displayed_given(void)
{
    return (s_displayed != EMBED_NULL) ? 0 : -1;
}

static int path_given(const ViewAtCfg *args)
{
    (void)cellul.copy(&(CatenaFinitaCfg){.dst = args->path_out, .src = s_displayed, .cap = PATH_MAX_LEN});
    return s_displayed[0] != '\0';
}

#define notice_post notice_given
#define cli_command_job s_test_job
#define cli_view_commands s_test_view
#define cli_view_commands_pane pane_given
#define cli_save_commands_all save_given
#define cli_save_commands_format format_given
#define job_runs_run s_test_runs
#define cli_job_commands_command job_given
#define editor_view_displayed displayed_given
#define view_path_at path_given
#include "ui/cli/src/command_line/item_commands.c"
#undef notice_post
#undef cli_command_job
#undef cli_view_commands
#undef cli_view_commands_pane
#undef cli_save_commands_all
#undef cli_save_commands_format
#undef job_runs_run
#undef cli_job_commands_command
#undef editor_view_displayed
#undef view_path_at

// ---- the fixture ----

void setUp(void)
{
    char why[ERR_MSG_MAX_LEN];
    VerbaLinea err_msg = {why, EMBED_SIZEOF(why), 0ULL};
    cli_unity_begun();
    TEST_ASSERT_TRUE(EMBED_CALL(command_line_commands.read, CommandsCfg, .err_msg = &err_msg));
    s_notice[0] = '\0';
    s_calls[0] = '\0';
    s_word[0] = '\0';
    s_chosen = "";
    s_displayed = EMBED_NULL;
    s_starts = 1;
    s_keyed = 0;
    s_terminal = 0;
}

void tearDown(void)
{
}

static int ran(const char *name, const CommandLineItem *item)
{
    const char *const words[1] = {"one"};
    int answer = -1;
    (void)cli_item_commands_command(
        &(CliViewCommandsCfg){.name = name, .words = words, .count = 1u, .item = item, .ran_out = &answer});
    return answer;
}

// the row `name` of the menus of the tree run with no words, as a press of its keys runs it
static int wordless(const char *name)
{
    CommandLineItem item;
    int answer = -1;
    TEST_ASSERT_TRUE_MESSAGE(menus_named(&(MenusCfg){.name = name, .item = &item}), name);
    (void)cli_item_commands_command(
        &(CliViewCommandsCfg){.name = name, .item = &item, .console = item.console, .root = "tree", .ran_out = &answer});
    return answer;
}

// ---- the cases ----

void test_a_command_of_no_menu_is_left_alone(void)
{
    TEST_ASSERT_EQUAL_INT(-1, ran("no-such-command", EMBED_NULL));
    TEST_ASSERT_NULL(cli_item_commands_key_taken());
    TEST_ASSERT_FALSE(cli_item_commands_terminal_taken());
}

void test_a_command_of_the_command_line_starts_in_the_terminal(void)
{
    // the row says that its command runs in the console
    const CommandLineItem item = {.label = "one", .command = "one", .needs = "", .input = "", .console = 1};
    TEST_ASSERT_EQUAL_INT(1, ran("one", &item));
    TEST_ASSERT_EQUAL_UINT(1u, s_count);
    TEST_ASSERT_TRUE(cli_item_commands_terminal_taken());
    TEST_ASSERT_FALSE(cli_item_commands_terminal_taken());
    s_starts = 0;
    TEST_ASSERT_EQUAL_INT(0, ran("one", &item));
    TEST_ASSERT_EQUAL_STRING("no tab is free", s_notice);
    TEST_ASSERT_FALSE(cli_item_commands_terminal_taken());
}

void test_a_command_of_the_editor_goes_on_as_a_key(void)
{
    TEST_ASSERT_EQUAL_INT(1, ran("undo", EMBED_NULL));
    TEST_ASSERT_EQUAL_STRING("undo", cli_item_commands_key_taken());
    TEST_ASSERT_NULL(cli_item_commands_key_taken());
    TEST_ASSERT_FALSE(cli_item_commands_terminal_taken());
}

void test_the_words_that_a_row_needs_are_the_ones_in_angle_brackets(void)
{
    TEST_ASSERT_TRUE(item_needs_words("<file>"));
    TEST_ASSERT_TRUE(item_needs_words("[--check] <file>..."));
    TEST_ASSERT_TRUE(item_needs_words("[--case] [--word] <text>"));
    TEST_ASSERT_FALSE(item_needs_words("[on|off <plugin>]"));
    TEST_ASSERT_FALSE(item_needs_words("[where <tool> [program]|forget <tool>]"));
    TEST_ASSERT_FALSE(item_needs_words("[--json"));
    TEST_ASSERT_FALSE(item_needs_words(""));
    TEST_ASSERT_FALSE(item_needs_words(EMBED_NULL));
}

void test_find_in_files_shows_the_search_pane_with_the_keys(void)
{
    TEST_ASSERT_EQUAL_INT(1, wordless("search"));
    TEST_ASSERT_EQUAL_STRING(" keys-search", s_calls);
    TEST_ASSERT_FALSE(cli_item_commands_terminal_taken());
    // with its text, the search runs in the terminal
    s_calls[0] = '\0';
    TEST_ASSERT_EQUAL_INT(1, ran("search", EMBED_NULL));
    TEST_ASSERT_EQUAL_STRING(" terminal-search", s_calls);
}

void test_format_document_formats_the_view(void)
{
    TEST_ASSERT_EQUAL_INT(1, wordless("format"));
    TEST_ASSERT_EQUAL_STRING(" format", s_calls);
    TEST_ASSERT_FALSE(cli_item_commands_terminal_taken());
}

void test_start_starts_the_chosen_job_or_asks_for_one(void)
{
    s_chosen = "build";
    TEST_ASSERT_EQUAL_INT(1, wordless("start"));
    TEST_ASSERT_EQUAL_STRING(" job-start build", s_calls);
    s_calls[0] = '\0';
    s_chosen = "";
    TEST_ASSERT_EQUAL_INT(1, wordless("start"));
    TEST_ASSERT_EQUAL_STRING(" ask-start", s_calls);
}

void test_a_row_that_needs_a_file_takes_the_file_on_display_after_a_save(void)
{
    static const char *const s_names[3] = {"run-without-debugging", "validate", "disasm-verify"};
    static const char *const s_given[3] = {" save-all terminal-run-without-debugging", " save-all terminal-validate",
                                           " save-all terminal-disasm-verify"};
    s_displayed = "src/a.c";
    for (unsigned int at = 0u; at < 3u; at += 1u)
    {
        s_calls[0] = '\0';
        TEST_ASSERT_EQUAL_INT(1, wordless(s_names[at]));
        TEST_ASSERT_EQUAL_STRING(s_given[at], s_calls);
        TEST_ASSERT_EQUAL_STRING("tree/src/a.c", s_word);
        TEST_ASSERT_TRUE(cli_item_commands_terminal_taken());
    }
    // a view with no file, and no view at all, ask for the words
    s_calls[0] = '\0';
    s_displayed = "";
    TEST_ASSERT_EQUAL_INT(1, wordless("validate"));
    s_displayed = EMBED_NULL;
    TEST_ASSERT_EQUAL_INT(1, wordless("validate"));
    TEST_ASSERT_EQUAL_STRING(" ask-validate ask-validate", s_calls);
}

void test_a_row_that_needs_other_words_asks_for_them(void)
{
    s_displayed = "src/a.c";
    TEST_ASSERT_EQUAL_INT(1, wordless("show"));
    TEST_ASSERT_EQUAL_INT(1, wordless("tessera"));
    TEST_ASSERT_EQUAL_INT(1, wordless("branch-merge"));
    TEST_ASSERT_EQUAL_STRING(" ask-show ask-tessera ask-branch-merge", s_calls);
    TEST_ASSERT_FALSE(cli_item_commands_terminal_taken());
    // a row whose words can all stay out runs with none
    s_calls[0] = '\0';
    TEST_ASSERT_EQUAL_INT(1, wordless("list"));
    TEST_ASSERT_EQUAL_STRING(" terminal-list", s_calls);
}

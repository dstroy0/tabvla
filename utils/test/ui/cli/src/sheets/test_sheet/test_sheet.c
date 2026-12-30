// tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
// SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
// test_sheet.c: the cases of one source, named below.
// Each function of the source gets a case that shows what it does. The source:
// ui/cli/src/sheets/sheet.c
//
// The source compiles here with stand-ins for the threads, the clone, the picker, the notices and the PATH. Thus no
// case starts a clone, opens a picker or changes the PATH of the reader. A job runs its call at once. The settings of
// the cases are in a folder of their own under build/
#include "base/system_calls/system_calls.h"
#include "includes/develop/toolchains/toolchains.h"
#include "ui/cli/src/command_line/command_line_entry.h"
#include "text/messages/messages.h"
#include "ui/cli/src/command_line/project_commands.h"
#include "ui/cli/src/sheets/sheet.h"
#include "ui/cli/src/sheets/sheet_rows.h"
#include "utils/test/src/ui/cli/unit/support/cli_unity.h"

// ---- the stand-ins ----

static char s_notice[ERR_MSG_MAX_LEN];

static void notice_given(const NoticesCfg *args)
{
    (void)cellul.copy(&(CatenaFinitaCfg){.dst = s_notice, .src = args->text, .cap = EMBED_SIZEOF(s_notice)});
}

// the top of the tree, EMBED_NULL for none
static const char *s_root;

static const char *root_given(void)
{
    return s_root;
}

// a job's start: it runs the call of the job at once, or it waits for the case where `s_jobs_wait` is 1
static int s_jobs_wait;
static Thread *s_job;

static int job_start_given(const ThreadCtx *args)
{
    s_job = args->thread;
    if (!s_jobs_wait)
    {
        args->thread->run(args->thread->context);
    }
    return 1;
}

static void job_waited_given(const ThreadCtx *args)
{
    (void)args;
}

// the clone that a case asked for, and the state that the step reads
static char s_clone_address[PATH_MAX_LEN];
static char s_clone_folder[PATH_MAX_LEN];
static CliProjectClone s_clone;

static int clone_given(const CliProjectCfg *args)
{
    (void)cellul.copy(&(CatenaFinitaCfg){.dst = s_clone_address, .src = args->address, .cap = PATH_MAX_LEN});
    (void)cellul.copy(&(CatenaFinitaCfg){.dst = s_clone_folder, .src = args->folder, .cap = PATH_MAX_LEN});
    return 1;
}

static const CliProjectClone *clone_read_given(void)
{
    return &s_clone;
}

static void (*s_picked)(const char *path);

static int pick_given(const CliProjectCfg *args)
{
    s_picked = args->picked;
    return 1;
}

static char s_path_added[NAME_MAX_LEN];

static int add_to_path_given(const ToolchainsErrMsgFolderCfg *args)
{
    (void)cellul.copy(&(CatenaFinitaCfg){.dst = s_path_added, .src = args->what, .cap = NAME_MAX_LEN});
    return 1;
}

static const ThreadNs s_test_thread = {.job_start = job_start_given, .job_waited = job_waited_given};
static const CliProjectCommandsNs s_test_project = {.clone = clone_given, .pick = pick_given};
static const ToolchainsErrMsgFolderNs s_test_path = {.add_to_path = add_to_path_given};

#define notice_post notice_given
#define command_line_root root_given
#define thread_internal s_test_thread
#define cli_project_commands s_test_project
#define cli_project_commands_clone_read clone_read_given
#define toolchains_err_msg_folder s_test_path
#include "ui/cli/src/sheets/sheet.c"
#undef notice_post
#undef command_line_root
#undef thread_internal
#undef cli_project_commands
#undef cli_project_commands_clone_read
#undef toolchains_err_msg_folder

// ---- the cases ----

void setUp(void)
{
    cli_unity_begun();
    char home[PATH_MAX_LEN];
    cli_unity_folder("sheet_home", home);
    (void)EMBED_CALL(query_name_internal.environment_set, QueryNameCtx, .name = "TABVLA_HOME", .value = home);
    (void)EMBED_CALL(plugins_off_table.set, PluginsOffCfg, .id = "matlab", .off = 0);
    s_root = "/trees/base";
    s_notice[0] = '\0';
    s_jobs_wait = 0;
    s_path_added[0] = '\0';
    s_clone_address[0] = '\0';
}

void tearDown(void)
{
    // each job ends before the next case
    if (s_jobs_wait && s_change.out && (EMBED_ATOMIC_LOAD(&s_change.ended) == 0u))
    {
        job_run(&s_change);
    }
    s_jobs_wait = 0;
    s_sheet.kind = CLI_SHEET_NONE;
    (void)cli_sheet_step();
    (void)cli_sheet_step();
    cli_sheet_closed();
    plugins_languages_end();
    cli_unity_parsed_released();
}

// the command `name` run with the word `word`, EMBED_NULL for none: whether it opened a sheet
static int opened(const char *name, const char *word)
{
    const char *const words[1] = {word};
    int ran = 0;
    return cli_sheet_command(&(CliViewCommandsCfg){
               .name = name, .words = words, .count = (word != EMBED_NULL) ? 1u : 0u, .ran_out = &ran}) &&
           ran;
}

static void typed(const char *text)
{
    EMBED_CALL(cli_sheet_table.typed, CliSheetCfg, .text = text, .length = CLI_UNITY_LENGTH(text));
}

static unsigned int key(const char *name)
{
    return EMBED_CALL(cli_sheet_table.key, CliSheetCfg, .name = name);
}

static unsigned int act(unsigned int which, unsigned int row)
{
    return EMBED_CALL(cli_sheet_table.act, CliSheetCfg, .act = which, .row = row);
}

void test_the_three_commands_open_their_sheets_and_words_leave_them_to_the_terminal(void)
{
    TEST_ASSERT_TRUE(opened("plugins", EMBED_NULL));
    TEST_ASSERT_EQUAL_UINT(CLI_SHEET_PLUGINS, cli_sheet()->kind);
    TEST_ASSERT_EQUAL_UINT(CLI_VIEW_OVER_SHEET, cli_view_commands_over_taken());
    const unsigned int serial = cli_sheet()->serial;
    TEST_ASSERT_TRUE(opened("clone", EMBED_NULL));
    TEST_ASSERT_EQUAL_UINT(CLI_SHEET_CLONE, cli_sheet()->kind);
    TEST_ASSERT_NOT_EQUAL_UINT(serial, cli_sheet()->serial);
    TEST_ASSERT_TRUE(opened("toolchains", EMBED_NULL));
    TEST_ASSERT_EQUAL_UINT(CLI_SHEET_TOOLCHAINS, cli_sheet()->kind);
    TEST_ASSERT_FALSE(opened("toolchains", "check"));
    TEST_ASSERT_FALSE(opened("save", EMBED_NULL));
}

void test_the_form_of_a_new_plugin_makes_its_preview_as_the_fields_change(void)
{
    TEST_ASSERT_TRUE(opened("new-plugin", EMBED_NULL));
    TEST_ASSERT_EQUAL_UINT(CLI_SHEET_PLUGIN_NEW, cli_sheet()->kind);
    TEST_ASSERT_FALSE(opened("new-plugin", "Quill"));
    TEST_ASSERT_FALSE(cli_sheet()->ready);
    CLI_TEST_ASSERT_CONTAINS("needs a name", cli_sheet()->line);
    typed("Quill");
    CLI_TEST_ASSERT_CONTAINS("needs an extension", cli_sheet()->line);
    (void)key("Tab");
    (void)key("Tab");
    typed("quill");
    TEST_ASSERT_TRUE(cli_sheet()->ready);
    TEST_ASSERT_EQUAL_STRING("", cli_sheet()->line);
    TEST_ASSERT_GREATER_THAN_UINT64(0ULL, cli_sheet()->sample_lines);
    TEST_ASSERT_GREATER_THAN_UINT64(10ULL, cli_sheet()->text_lines);
    for (unsigned int at = 0u; at < 5u; at += 1u)
    {
        (void)key("Backspace");
    }
    TEST_ASSERT_FALSE(cli_sheet()->ready);
}

void test_down_and_up_step_the_plugin_that_a_new_one_starts_from(void)
{
    (void)opened("new-plugin", EMBED_NULL);
    (void)key("Down");
    TEST_ASSERT_EQUAL_UINT64(0ULL, cli_sheet()->field[CLI_SHEET_PLUGIN_FROM].length);
    EMBED_CALL(cli_sheet_table.focus, CliSheetCfg, .at = CLI_SHEET_PLUGIN_FROM);
    (void)key("Down");
    TEST_ASSERT_GREATER_THAN_UINT64(0ULL, cli_sheet()->field[CLI_SHEET_PLUGIN_FROM].length);
    (void)key("Up");
    TEST_ASSERT_EQUAL_UINT64(0ULL, cli_sheet()->field[CLI_SHEET_PLUGIN_FROM].length);
}

void test_create_writes_the_plugin_once_and_replace_writes_over_it(void)
{
    (void)opened("new-plugin", EMBED_NULL);
    (void)act(CLI_SHEET_ACT_CREATE, 0u);
    TEST_ASSERT_EQUAL_UINT(CLI_SHEET_ACT_NONE, cli_sheet()->head[2]);
    typed("Reed");
    EMBED_CALL(cli_sheet_table.focus, CliSheetCfg, .at = CLI_SHEET_PLUGIN_EXTENSIONS);
    typed("reed");
    (void)act(CLI_SHEET_ACT_REPLACE, 0u);
    TEST_ASSERT_TRUE(cli_sheet()->replace);
    TEST_ASSERT_EQUAL_UINT(CLI_SHEET_STAYS, key("Enter"));
    CLI_TEST_ASSERT_CONTAINS("Made ", cli_sheet()->line);
    CLI_TEST_ASSERT_CONTAINS("reed", cli_sheet()->line);
    TEST_ASSERT_EQUAL_UINT(CLI_SHEET_ACT_OPEN_FOLDER, cli_sheet()->head[2]);
    (void)act(CLI_SHEET_ACT_REPLACE, 0u);
    (void)act(CLI_SHEET_ACT_CREATE, 0u);
    CLI_TEST_ASSERT_CONTAINS("is there already", cli_sheet()->line);
    TEST_ASSERT_EQUAL_UINT(CLI_SHEET_CLOSES, key("Escape"));
}

void test_a_field_of_the_form_that_is_full_names_itself(void)
{
    static char s_long[PATH_MAX_LEN];
    memor.set(&(MemoriaCfg){.dst = s_long, .val = 'a', .bytes = EMBED_SIZEOF(s_long)});
    (void)opened("new-plugin", EMBED_NULL);
    EMBED_CALL(cli_sheet_table.focus, CliSheetCfg, .at = CLI_SHEET_PLUGIN_KEYWORDS);
    EMBED_CALL(cli_sheet_table.typed, CliSheetCfg, .text = s_long, .length = EMBED_SIZEOF(s_long));
    CLI_TEST_ASSERT_CONTAINS("Keywords", s_notice);
    TEST_ASSERT_EQUAL_UINT64(0ULL, cli_sheet()->field[CLI_SHEET_PLUGIN_KEYWORDS].length);
}

void test_the_search_shows_the_items_that_have_its_text_in_any_case(void)
{
    (void)opened("plugins", EMBED_NULL);
    const unsigned int all = cli_sheet()->count;
    typed("OCTa");
    TEST_ASSERT_EQUAL_UINT(1u, cli_sheet()->count);
    TEST_ASSERT_EQUAL_STRING("octave", cli_sheet_row(0u)->id);
    TEST_ASSERT_NULL(cli_sheet_row(1u));
    typed("zz");
    TEST_ASSERT_EQUAL_UINT(0u, cli_sheet()->count);
    for (unsigned int at = 0u; at < 6u; at += 1u)
    {
        (void)key("Backspace");
    }
    TEST_ASSERT_EQUAL_UINT(all, cli_sheet()->count);
}

void test_a_search_of_the_toolchains_shows_the_group_of_each_item_found(void)
{
    (void)opened("toolchains", EMBED_NULL);
    TEST_ASSERT_TRUE(cli_sheet_step());
    TEST_ASSERT_GREATER_THAN_UINT(10u, cli_sheet()->count);
    typed("clangd");
    TEST_ASSERT_GREATER_OR_EQUAL_UINT(2u, cli_sheet()->count);
    TEST_ASSERT_EQUAL_UINT(CLI_SHEET_ROW_GROUP, cli_sheet_row(0u)->kind);
    TEST_ASSERT_EQUAL_UINT(CLI_SHEET_ROW_ITEM, cli_sheet_row(1u)->kind);
}

void test_the_switch_turns_a_plugin_off_and_the_search_stays(void)
{
    (void)opened("plugins", EMBED_NULL);
    typed("matlab");
    TEST_ASSERT_EQUAL_UINT(CLI_SHEET_MARK_ON, cli_sheet_row(0u)->mark);
    (void)act(CLI_SHEET_ACT_SWITCH, 0u);
    TEST_ASSERT_EQUAL_UINT(1u, cli_sheet()->count);
    TEST_ASSERT_EQUAL_UINT(CLI_SHEET_MARK_OFF, cli_sheet_row(0u)->mark);
    (void)act(CLI_SHEET_ACT_SWITCH, 0u);
    TEST_ASSERT_EQUAL_UINT(CLI_SHEET_MARK_ON, cli_sheet_row(0u)->mark);
}

void test_a_group_and_a_toolchain_go_in_by_their_forms_and_out_by_their_buttons(void)
{
    (void)opened("toolchains", EMBED_NULL);
    (void)cli_sheet_step();
    (void)act(CLI_SHEET_ACT_GROUP_ADD, 0u);
    TEST_ASSERT_EQUAL_UINT(CLI_SHEET_GROUP_ADD, cli_sheet()->kind);
    typed("Mine");
    TEST_ASSERT_EQUAL_UINT(CLI_SHEET_STAYS, key("Enter"));
    TEST_ASSERT_EQUAL_UINT(CLI_SHEET_TOOLCHAINS, cli_sheet()->kind);
    (void)cli_sheet_step();
    TEST_ASSERT_EQUAL_STRING("Mine", cli_sheet_row(cli_sheet()->count - 1u)->title);
    (void)act(CLI_SHEET_ACT_TOOLCHAIN_ADD, 0u);
    static const char *const s_texts[6] = {"Sweepy", "Mine", "a check", "git", "--version", "https://example.org/"};
    for (unsigned int at = 0u; at < 6u; at += 1u)
    {
        TEST_ASSERT_EQUAL_UINT(at, cli_sheet()->focused);
        typed(s_texts[at]);
        (void)key("Tab");
    }
    (void)key("Enter");
    (void)cli_sheet_step();
    typed("sweepy");
    TEST_ASSERT_EQUAL_UINT(2u, cli_sheet()->count);
    TEST_ASSERT_EQUAL_UINT(CLI_SHEET_ACT_REMOVE, cli_sheet_row(1u)->act[2]);
    (void)act(CLI_SHEET_ACT_REMOVE, 1u);
    (void)cli_sheet_step();
    TEST_ASSERT_EQUAL_UINT(0u, cli_sheet()->count);
    for (unsigned int at = 0u; at < 6u; at += 1u)
    {
        (void)key("Backspace");
    }
    const unsigned int last = cli_sheet()->count - 1u;
    TEST_ASSERT_EQUAL_UINT(CLI_SHEET_ACT_GROUP_REMOVE, cli_sheet_row(last)->act[0]);
    (void)act(CLI_SHEET_ACT_GROUP_REMOVE, last);
    (void)cli_sheet_step();
    TEST_ASSERT_EQUAL_UINT(last, cli_sheet()->count);
}

void test_a_form_with_no_name_says_so_and_a_cancel_goes_back_to_the_list(void)
{
    (void)opened("toolchains", EMBED_NULL);
    (void)cli_sheet_step();
    (void)act(CLI_SHEET_ACT_TOOLCHAIN_ADD, 0u);
    (void)act(CLI_SHEET_ACT_ADD, 0u);
    TEST_ASSERT_EQUAL_STRING(command_line_message("sheet.no-name"), s_notice);
    TEST_ASSERT_EQUAL_UINT(CLI_SHEET_TOOLCHAIN_ADD, cli_sheet()->kind);
    TEST_ASSERT_EQUAL_UINT(CLI_SHEET_STAYS, key("Escape"));
    TEST_ASSERT_EQUAL_UINT(CLI_SHEET_TOOLCHAINS, cli_sheet()->kind);
    TEST_ASSERT_EQUAL_UINT(CLI_SHEET_CLOSES, key("Escape"));
}

void test_a_change_that_comes_while_one_runs_says_so(void)
{
    s_jobs_wait = 1;
    (void)opened("toolchains", EMBED_NULL);
    TEST_ASSERT_TRUE(cli_sheet_waits());
    TEST_ASSERT_TRUE(cli_sheet()->working);
    TEST_ASSERT_FALSE(cli_sheet_step());
    (void)act(CLI_SHEET_ACT_CHECK, 0u);
    TEST_ASSERT_EQUAL_STRING(command_line_message("sheet.change-runs"), s_notice);
}

void test_a_toolchain_goes_to_the_path_a_folder_or_the_terminal(void)
{
    (void)opened("toolchains", EMBED_NULL);
    (void)cli_sheet_step();
    (void)act(CLI_SHEET_ACT_IMP_PATH, 0u);
    TEST_ASSERT_EQUAL_STRING("imp", s_path_added);
    (void)cli_sheet_step();
    const CliSheetRow *const row = cli_sheet_row(1u);
    char id[CLI_SHEET_ID];
    (void)cellul.copy(&(CatenaFinitaCfg){.dst = id, .src = row->id, .cap = EMBED_SIZEOF(id)});
    (void)act(CLI_SHEET_ACT_PATH, 1u);
    TEST_ASSERT_EQUAL_STRING(id, s_path_added);
    (void)cli_sheet_step();
    // the folder that the picker gives has none of the tool's programs, and the reader gets why
    (void)act(CLI_SHEET_ACT_CHOOSE, 1u);
    s_notice[0] = '\0';
    s_picked("/no/such/folder");
    (void)cli_sheet_step();
    TEST_ASSERT_TRUE(s_notice[0] != '\0');
    TEST_ASSERT_EQUAL_UINT(CLI_SHEET_COMMAND, act(CLI_SHEET_ACT_INSTALL, 1u));
    unsigned int count = 0u;
    const char *const *const words = cli_sheet_words(&count);
    TEST_ASSERT_EQUAL_UINT(3u, count);
    TEST_ASSERT_EQUAL_STRING("toolchains", words[0]);
    TEST_ASSERT_EQUAL_STRING("install", words[1]);
    TEST_ASSERT_EQUAL_STRING(id, words[2]);
}

void test_a_clone_goes_beside_the_tree_or_where_the_reader_says(void)
{
    (void)opened("clone", EMBED_NULL);
    TEST_ASSERT_EQUAL_STRING(CLI_GIT_ORIOR, cli_sheet()->field[0].text);
    TEST_ASSERT_FALSE(cli_sheet()->elsewhere);
    s_clone = (CliProjectClone){.out = 1, .stage = "sheet.stage-receiving", .percent = 62u, .target = "/trees/orior"};
    (void)key("Enter");
    TEST_ASSERT_EQUAL_STRING(CLI_GIT_ORIOR, s_clone_address);
    TEST_ASSERT_EQUAL_STRING("/trees", s_clone_folder);
    TEST_ASSERT_TRUE(cli_sheet()->cloning);
    TEST_ASSERT_TRUE(cli_sheet_step());
    TEST_ASSERT_EQUAL_UINT(62u, cli_sheet()->percent);
    // nothing new came, and the fields take no text while the clone runs
    TEST_ASSERT_FALSE(cli_sheet_step());
    typed("x");
    TEST_ASSERT_EQUAL_STRING(CLI_GIT_ORIOR, cli_sheet()->field[0].text);
    s_clone.out = 0;
    s_clone.cloned = 1;
    TEST_ASSERT_TRUE(cli_sheet_step());
    TEST_ASSERT_FALSE(cli_sheet()->cloning);
    CLI_TEST_ASSERT_CONTAINS("/trees/orior", cli_sheet()->line);
    // a folder from the picker makes the choice
    (void)act(CLI_SHEET_ACT_CHOOSE, 0u);
    s_picked("/elsewhere");
    TEST_ASSERT_TRUE(cli_sheet()->elsewhere);
    (void)act(CLI_SHEET_ACT_CLONE, 0u);
    TEST_ASSERT_EQUAL_STRING("/elsewhere", s_clone_folder);
    s_clone.cloned = 0;
    (void)cli_sheet_step();
    TEST_ASSERT_EQUAL_STRING("", cli_sheet()->line);
}

void test_with_no_tree_open_a_clone_goes_to_a_folder_of_the_reader(void)
{
    s_root = EMBED_NULL;
    (void)opened("clone", EMBED_NULL);
    TEST_ASSERT_TRUE(cli_sheet()->elsewhere);
    TEST_ASSERT_TRUE(cli_sheet()->field[1].length != 0ULL);
    (void)act(CLI_SHEET_ACT_BESIDE, 0u);
    TEST_ASSERT_TRUE(cli_sheet()->elsewhere);
    TEST_ASSERT_EQUAL_UINT(CLI_SHEET_CLOSES, act(CLI_SHEET_ACT_CANCEL, 0u));
}

void test_each_act_with_a_button_has_a_label(void)
{
    for (unsigned int which = 1u; which < CLI_SHEET_ACTS; which += 1u)
    {
        const char *const label = cli_sheet_label(which);
        // a message that no catalog has gives its ID back
        TEST_ASSERT_TRUE((which == CLI_SHEET_ACT_SWITCH) || (command_line_message(label) != label));
    }
}

// tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
// SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
// item_commands.c: the commands that run by their row of the menus. The row says that a command runs at a terminal or
// in the console, or that it needs the editor. A command of the console that needs words, and that came with none,
// takes them from the view
#include "item_commands.h"

#include "command_job.h"
#include "job_commands.h"
#include "save_commands.h"

#include "../../../../includes/develop/editor/view.h"
#include "../../../../includes/develop/runner/job_runs.h"
#include "base/system_calls/system_calls.h"
#include "program/command_line/command_line.h"

static char s_key[LABEL_MAX_LEN];
static int s_keyed;
static int s_terminal;

// the command of the command line begun in a tab of its own. 1, or 0 with a notice that says why not
static int item_started(const CliViewCommandsCfg *args)
{
    char why[ERR_MSG_MAX_LEN];
    VerbaLinea err_msg = {why, EMBED_SIZEOF(why), 0ULL};
    if (!EMBED_CALL(cli_command_job.start, CliCommandJobCfg, .name = args->name, .item = args->item,
                    .words = args->words, .count = args->count, .root = args->root, .err_msg = &err_msg))
    {
        (void)mmgr_line_finish(&err_msg);
        notice_post(&(NoticesCfg){.text = why, .failed = 1});
        return 0;
    }
    s_terminal = 1;
    return 1;
}

// whether `one` reads `other` whole
static int item_is(const char *one, const char *other)
{
    return (one != EMBED_NULL) && cellul.eq(&(CatenaFinitaCfg){.src = one, .other = other, .cap = LABEL_MAX_LEN});
}

// Whether the words `given` of a row start with one that the command cannot run without. A word that it needs is in
// angle brackets. The words in square brackets ahead of it can stay out
static int item_needs_words(const char *given)
{
    const char *at = (given != EMBED_NULL) ? given : "";
    unsigned long long left = cellul.len(&(CatenaFinitaCfg){.src = at, .cap = ERR_MSG_MAX_LEN});
    while ((left != 0ULL) && (at[0] == '['))
    {
        const char *const end = cellul.chr(&(CatenaFinitaCfg){.src = at, .cap = left, .byte = ']'});
        const unsigned long long passed = (end != EMBED_NULL) ? (unsigned long long)(end - at) + 1ULL : left;
        const unsigned long long blank =
            cellul.span(&(CatenaFinitaCfg){.src = at + passed, .other = " ", .cap = left - passed});
        at += passed + blank;
        left -= passed + blank;
    }
    return (left != 0ULL) && (at[0] == '<');
}

// the Search pane shown, and its field takes the keys
static int item_searches(const CliViewCommandsCfg *args)
{
    (void)args;
    return cli_view_commands_pane("search", CLI_VIEW_PANE_KEYS);
}

// the text of the view on display formatted
static int item_formats(const CliViewCommandsCfg *args)
{
    (void)args;
    return cli_save_commands_format();
}

// the chosen job started with the values of its form, as the Run pane starts it
static int item_starts(const CliViewCommandsCfg *args)
{
    const char *const id = EMBED_CALL(job_runs_run.chosen, JobRunsRunCfg, .root = args->root);
    if (id[0] == '\0')
    {
        return EMBED_CALL(cli_view_commands.ask, CliViewCommandsCfg, .name = args->name);
    }
    int ran = 0;
    (void)cli_job_commands_command(&(CliViewCommandsCfg){
        .name = "job-start", .words = &id, .count = 1u, .root = args->root, .now_ms = args->now_ms, .ran_out = &ran});
    return ran;
}

// The command of the row `item` run without the words that it needs. A row that needs a file on display takes that
// file, after a save of each changed view. Any other row asks for its words
static int item_wordless(const CliViewCommandsCfg *args, const CommandLineItem *item)
{
    static const struct
    {
        const char *name;
        int (*run)(const CliViewCommandsCfg *args);
    } s_wordless[] = {
        {"format", item_formats},
        {"search", item_searches},
        {"start", item_starts},
    };
    for (unsigned int at = 0u; at < EMBED_SIZEOF(s_wordless) / EMBED_SIZEOF(s_wordless[0]); at += 1u)
    {
        if (item_is(args->name, s_wordless[at].name))
        {
            return s_wordless[at].run(args);
        }
    }
    char relative[PATH_MAX_LEN];
    const int displayed = editor_view_displayed();
    // the view on display is among the views where it is not negative
    if (!item_is(item->needs, "tab") || (displayed < 0) || (args->root == EMBED_NULL) ||
        !view_path_at(&(ViewAtCfg){.at = (unsigned int)displayed, .path_out = relative}))
    {
        return EMBED_CALL(cli_view_commands.ask, CliViewCommandsCfg, .name = args->name);
    }
    (void)cli_save_commands_all(0);
    char full[PATH_MAX_LEN];
    EMBED_CALL(root_internal.full, JupyterRootCtx, .root = args->root, .relative = relative, .joined = full);
    const char *const word = full;
    CliViewCommandsCfg worded = *args;
    worded.words = &word;
    worded.count = 1u;
    return item_started(&worded);
}

// Whether `name` is a command of the editor. The row of the menus says that it needs the editor, and the view says that
// it runs the name
static int item_edits(const char *name)
{
    CommandLineItem item;
    return menus_named(&(MenusCfg){.name = name, .item = &item}) && (item.needs != EMBED_NULL) &&
           cellul.eq(&(CatenaFinitaCfg){.src = item.needs, .other = "editor", .cap = LABEL_MAX_LEN}) &&
           view_command_known(&(ViewAtCfg){.key = name});
}

const char *cli_item_commands_key_taken(void)
{
    const int keyed = s_keyed;
    s_keyed = 0;
    return keyed ? s_key : EMBED_NULL;
}

int cli_item_commands_terminal_taken(void)
{
    const int terminal = s_terminal;
    s_terminal = 0;
    return terminal;
}

int cli_item_commands_command(const CliViewCommandsCfg *args)
{
    CommandLineItem item;
    if (EMBED_CALL(cli_command_job.is, CliCommandJobCfg, .name = args->name, .item = args->item, .item_out = &item))
    {
        const int worded = (args->count != 0u) && (args->words[0][0] != '\0');
        *args->ran_out = (worded || !item_needs_words(item.args)) ? item_started(args) : item_wordless(args, &item);
        return 1;
    }
    if (!item_edits(args->name))
    {
        return 0;
    }
    // a command that the view knows is far inside the bytes of a label
    VerbaLinea line = {s_key, EMBED_SIZEOF(s_key), 0ULL};
    mmgr_line_put(&line, args->name);
    s_keyed = mmgr_line_finish(&line) != 0ULL;
    *args->ran_out = s_keyed;
    return 1;
}

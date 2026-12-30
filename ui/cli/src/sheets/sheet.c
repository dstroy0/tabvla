// tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
// SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
// sheet.c: the sheet that is open, its fields and its rows, and the acts of its buttons. The thread of the view alone
// reads and writes the sheet. A search for the toolchains, and each change of one, runs on a job of its own. The job
// fills a record, and the step of the view takes that record in
#include "sheet.h"

#include "../../../../includes/develop/toolchains/toolchains.h"
#include "../code/git.h"
#include "../command_line/project_commands.h"
#include "../plugins/plugins_off.h"
#include "ascii_persona_bitorum/ascii_persona_bitorum.h"
#include "../command_line/command_line_entry.h"
#include "program/command_line/command_line_internal.h"
#include "../plugins/plugins_calls.h"
#include "sheet_plugin.h"
#include "sheet_rows.h"
#include "text/messages/messages.h"
#include "text/text.h"

// the most words of a command that an act asks for, and of the addition of a toolchain
#define SHEET_WORDS 4u
#define SHEET_ADD_WORDS 12u
// the fields of the form that adds a toolchain
#define SHEET_ADD_FIELDS 6u

static CliSheet s_sheet;
static CliSheetRows s_rows;
static const char *s_words[SHEET_WORDS];
static char s_word_id[CLI_SHEET_ID];
// the toolchain that the open picker of the system chooses a folder for, empty where the picker is for the clone
static char s_picked_id[CLI_SHEET_ID];
// the folder of the plugin that the form made last
static char s_made[PATH_MAX_LEN];

// A job of the toolchains: one change, with its toolchain and its texts, and then the search. The thread of the job
// alone has the record from its start until `ended` is 1. `out` is 1 until the step takes the record in. `failed` is 1
// where the change did not go through, and `told` has what came of it
typedef struct
{
    Thread thread;
    embed_atomic_u32 ended;
    int out;
    unsigned int act;
    int versions;
    char id[CLI_SHEET_ID];
    char text[SHEET_ADD_FIELDS][PATH_MAX_LEN];
    int failed;
    char told[ERR_MSG_MAX_LEN];
    char line[CLI_SHEET_DETAIL * 2u];
    CliSheetRows rows;
} SheetJob;

// the change with its quick search, and the search that also asks for the versions
static SheetJob s_change;
static SheetJob s_versions;
static void (*s_woken)(void);

// ---- the open sheet ----

const CliSheet *cli_sheet(void)
{
    return &s_sheet;
}

const CliSheetRow *cli_sheet_row(unsigned int at)
{
    return (at < s_sheet.count) ? &s_rows.row[s_sheet.shown[at]] : EMBED_NULL;
}

const char *cli_sheet_label(unsigned int act)
{
    static const char *const s_labels[CLI_SHEET_ACTS] = {
        [CLI_SHEET_ACT_NONE] = "",
        [CLI_SHEET_ACT_CHECK] = "sheet.check-again",
        [CLI_SHEET_ACT_TOOLCHAIN_ADD] = "sheet.add-toolchain",
        [CLI_SHEET_ACT_GROUP_ADD] = "sheet.add-group",
        [CLI_SHEET_ACT_IMP_PATH] = "sheet.add-imp",
        [CLI_SHEET_ACT_CHOOSE] = "sheet.choose-folder",
        [CLI_SHEET_ACT_FORGET] = "sheet.forget-folder",
        [CLI_SHEET_ACT_PAGE] = "sheet.install-page",
        [CLI_SHEET_ACT_INSTALL] = "sheet.install",
        [CLI_SHEET_ACT_PATH] = "sheet.add-to-path",
        [CLI_SHEET_ACT_USE] = "sheet.use-this-folder",
        [CLI_SHEET_ACT_REMOVE] = "sheet.remove",
        [CLI_SHEET_ACT_GROUP_REMOVE] = "sheet.remove-group",
        [CLI_SHEET_ACT_PLUGINS_FOLDER] = "sheet.open-plugins-folder",
        [CLI_SHEET_ACT_RELOAD] = "sheet.reload",
        [CLI_SHEET_ACT_SWITCH] = "",
        [CLI_SHEET_ACT_BESIDE] = "sheet.beside",
        [CLI_SHEET_ACT_ELSEWHERE] = "sheet.elsewhere",
        [CLI_SHEET_ACT_CLONE] = "sheet.clone",
        [CLI_SHEET_ACT_ADD] = "sheet.add",
        [CLI_SHEET_ACT_CANCEL] = "sheet.cancel",
        [CLI_SHEET_ACT_CREATE] = "sheet.create",
        [CLI_SHEET_ACT_REPLACE] = "sheet.replace",
        [CLI_SHEET_ACT_OPEN_FOLDER] = "sheet.open-folder",
    };
    return s_labels[(act < CLI_SHEET_ACTS) ? act : CLI_SHEET_ACT_NONE];
}

const char *const *cli_sheet_words(unsigned int *count_out)
{
    unsigned int count = 0u;
    while ((count < SHEET_WORDS) && (s_words[count] != EMBED_NULL))
    {
        count += 1u;
    }
    *count_out = count;
    return s_words;
}

static void sheet_told(const char *text, int failed)
{
    notice_post(&(NoticesCfg){.text = text, .failed = failed});
}

// `text` made the text of the field `at`
static void sheet_field_text(unsigned int at, const char *text)
{
    CliSheetField *const field = &s_sheet.field[at];
    VerbaLinea line = {field->text, EMBED_SIZEOF(field->text), 0ULL};
    mmgr_line_put(&line, text);
    field->length = mmgr_line_finish(&line);
    field->text[field->length] = '\0';
}

// 1 where `text` has the text of the search in it, with no regard to ASCII case. The walk goes from one place of the
// first character to the next
static int sheet_has(const char *text, const CliSheetField *search)
{
    const embed_u8 byte = (embed_u8)search->text[0];
    // each byte is one character of the set that the walk stops at
    const char first[3] = {(char)ascii.lower(&(AsciiCfg){.byte = byte}), (char)ascii.upper(&(AsciiCfg){.byte = byte}),
                           '\0'};
    const unsigned long long size = cellul.len(&(CatenaFinitaCfg){.src = text, .cap = CLI_SHEET_NOTE});
    int has = 0;
    for (unsigned long long at = 0ULL; !has && ((at + search->length) <= size); at += 1ULL)
    {
        at += cellul.span_not(&(CatenaFinitaCfg){.src = text + at, .other = first, .cap = CLI_SHEET_NOTE});
        has = ((at + search->length) <= size) &&
              EMBED_CALL(text_size_one.same_folded, TextSizeOneCfg, .size = search->length, .one = text + at,
                         .other_pointer = search->text);
    }
    return has;
}

// The rows that show: with a search, the items that have its text in their id, title or note, and the groups of
// those. With none, every row
static void sheet_filter(void)
{
    const int searches = (s_sheet.kind == CLI_SHEET_PLUGINS) || (s_sheet.kind == CLI_SHEET_TOOLCHAINS);
    const CliSheetField *const search = &s_sheet.field[0];
    s_sheet.count = 0u;
    unsigned int group = CLI_SHEET_ROWS;
    for (unsigned int at = 0u; searches && (at < s_rows.count); at += 1u)
    {
        const CliSheetRow *const row = &s_rows.row[at];
        if ((row->kind == CLI_SHEET_ROW_GROUP) && (search->length != 0ULL))
        {
            group = at;
            continue;
        }
        const char *const texts[3] = {row->id, row->title, row->note};
        int has = search->length == 0ULL;
        for (unsigned int text = 0u; !has && (text < 3u); text += 1u)
        {
            has = sheet_has(texts[text], search);
        }
        if (!has)
        {
            continue;
        }
        if (group != CLI_SHEET_ROWS)
        {
            s_sheet.shown[s_sheet.count] = group;
            s_sheet.count += 1u;
            group = CLI_SHEET_ROWS;
        }
        s_sheet.shown[s_sheet.count] = at;
        s_sheet.count += 1u;
    }
}

// a sheet of the kind `kind` begun with its title alone
static void sheet_begun(unsigned int kind, const char *title)
{
    const unsigned int serial = s_sheet.serial + 1u;
    memor.set(&(MemoriaCfg){.dst = &s_sheet, .val = 0, .bytes = EMBED_SIZEOF(s_sheet)});
    s_rows.count = 0u;
    s_sheet.kind = kind;
    s_sheet.serial = serial;
    s_sheet.title = title;
}

// a field more, with the ID of its label and of its hint
static void sheet_field(const char *label, const char *hint)
{
    s_sheet.field[s_sheet.fields].label = label;
    s_sheet.field[s_sheet.fields].hint = hint;
    s_sheet.fields += 1u;
}

// ---- the jobs of the toolchains ----

// whether imp is on the PATH, as a sentence into `out`
static void job_line(char *out, unsigned long long capacity)
{
    char folder[PATH_MAX_LEN];
    char why[ERR_MSG_MAX_LEN];
    VerbaLinea err_msg = {why, EMBED_SIZEOF(why), 0ULL};
    int on_path = 0;
    VerbaLinea line = {out, capacity, 0ULL};
    if (EMBED_CALL(toolchains_err_msg_folder_on_path.own, ToolchainsErrMsgFolderOnPathCfg, .folder = folder,
                   .on_path = &on_path, .err_msg = &err_msg))
    {
        command_line_message_put(
            &(MessageCfg){.id = on_path ? "command-line-toolchains.imp-on-path" : "sheet.imp-not-on-path",
                          .out = &line,
                          .names = (const char *const[]){"folder"},
                          .values = (const char *const[]){folder},
                          .count = 1u});
    }
    out[mmgr_line_finish(&line)] = '\0';
}

// the toolchain of the job added with its texts: its name, group, purpose, programs, version words and install page. 1,
// or 0 with why given
static int job_added(const SheetJob *job, VerbaLinea *out, VerbaLinea *err_msg)
{
    static const char *const s_options[SHEET_ADD_FIELDS] = {"",          "--group",   "--for",
                                                            "--program", "--version", "--install"};
    const char *words[SHEET_ADD_WORDS] = {job->text[0]};
    unsigned int count = 1u;
    for (unsigned int at = 1u; at < SHEET_ADD_FIELDS; at += 1u)
    {
        if (job->text[at][0] != '\0')
        {
            words[count] = s_options[at];
            words[count + 1u] = job->text[at];
            count += 2u;
        }
    }
    return EMBED_CALL(command_line_out_err_msg_internal.toolchain_add, CommandLineOutErrMsgCtx, .words = words,
                      .count = count, .out = out, .err_msg = err_msg);
}

// the change of the job made: 1, or 0 with why given
static int job_changed(const SheetJob *job, VerbaLinea *out, VerbaLinea *err_msg)
{
    char folder[PATH_MAX_LEN];
    char program[PATH_MAX_LEN];
    switch (job->act)
    {
    case CLI_SHEET_ACT_IMP_PATH:
        return EMBED_CALL(toolchains_err_msg_folder.add_to_path, ToolchainsErrMsgFolderCfg, .what = "imp",
                          .folder = folder, .err_msg = err_msg);
    case CLI_SHEET_ACT_PATH:
        return EMBED_CALL(toolchains_err_msg_folder.add_to_path, ToolchainsErrMsgFolderCfg, .what = job->id,
                          .folder = folder, .err_msg = err_msg);
    case CLI_SHEET_ACT_CHOOSE:
        return EMBED_CALL(toolchains_id.choose, ToolchainsIdCfg, .id = job->id, .folder_read = job->text[0],
                          .program = program, .err_msg = err_msg);
    case CLI_SHEET_ACT_USE:
        return EMBED_CALL(toolchains_found_folder, ToolchainsIdFolderCfg, .id = job->id, .folder = folder) &&
               EMBED_CALL(toolchains_id.choose, ToolchainsIdCfg, .id = job->id, .folder_read = folder,
                          .program = program, .err_msg = err_msg);
    case CLI_SHEET_ACT_FORGET:
        return EMBED_CALL(toolchains_id_err_msg.forget, ToolchainsIdErrMsgCfg, .id = job->id, .err_msg = err_msg);
    case CLI_SHEET_ACT_REMOVE:
        return EMBED_CALL(toolchains_id_err_msg.remove, ToolchainsIdErrMsgCfg, .id = job->id, .err_msg = err_msg);
    case CLI_SHEET_ACT_PAGE:
        return EMBED_CALL(toolchains_id_err_msg.open_install, ToolchainsIdErrMsgCfg, .id = job->id, .out = out,
                          .err_msg = err_msg);
    case CLI_SHEET_ACT_ADD:
        return job_added(job, out, err_msg);
    case CLI_SHEET_ACT_GROUP_ADD:
        return EMBED_CALL(toolchains_err_msg_name.add_group, ToolchainsErrMsgNameCfg, .name = job->text[0],
                          .err_msg = err_msg);
    case CLI_SHEET_ACT_GROUP_REMOVE:
        return EMBED_CALL(toolchains_err_msg_name.remove_group, ToolchainsErrMsgNameCfg, .name = job->text[0],
                          .err_msg = err_msg);
    default:
        // a job with no change is a search alone
        return 1;
    }
}

// the job run on its thread: its change, then the search. A close of the program waits for its end, because the run
// holds a pass of the pool
static void job_run(void *context)
{
    SheetJob *const job = context;
    PlatformPoolPass pass;
    if (platform_pool_pass_entered(&pass))
    {
        char out_text[PATH_MAX_LEN * 2u];
        VerbaLinea out = {out_text, EMBED_SIZEOF(out_text), 0ULL};
        VerbaLinea err_msg = {job->told, EMBED_SIZEOF(job->told), 0ULL};
        job->failed = !job_changed(job, &out, &err_msg);
        job->told[mmgr_line_finish(&err_msg)] = '\0';
        cli_sheet_rows_toolchains(&job->rows, job->versions);
        job_line(job->line, EMBED_SIZEOF(job->line));
        platform_pool_pass_left(&pass);
    }
    void (*const woken)(void) = s_woken;
    EMBED_ATOMIC_STORE(&job->ended, 1u);
    if (woken != EMBED_NULL)
    {
        woken();
    }
}

// the job begun, or run here where the ring of the jobs cannot start it
static void job_begun(SheetJob *job)
{
    job->out = 1;
    job->failed = 0;
    job->told[0] = '\0';
    job->rows.count = 0u;
    EMBED_ATOMIC_STORE(&job->ended, 0u);
    job->thread = (Thread){job_run, job, PLATFORM_PRIORITY_WORK, {0}, 0u};
    if (!EMBED_CALL(thread_internal.job_start, ThreadCtx, .thread = &job->thread))
    {
        job_run(job);
    }
    s_sheet.working = 1;
}

// The change `act` of the toolchain `id` begun, with the texts that its caller put in the record. A change that comes
// while another runs has a notice, and does nothing
static void change_begun(unsigned int act, const char *id)
{
    s_change.act = act;
    s_change.versions = 0;
    VerbaLinea line = {s_change.id, EMBED_SIZEOF(s_change.id), 0ULL};
    mmgr_line_put(&line, id);
    s_change.id[mmgr_line_finish(&line)] = '\0';
    job_begun(&s_change);
}

// 1 where no change runs, else 0 with a notice
static int change_free(void)
{
    if (s_change.out)
    {
        sheet_told(command_line_message("sheet.change-runs"), 1);
    }
    return !s_change.out;
}

// `text` made the text `at` of the change
static void change_text(unsigned int at, const char *text)
{
    VerbaLinea line = {s_change.text[at], PATH_MAX_LEN, 0ULL};
    mmgr_line_put(&line, text);
    s_change.text[at][mmgr_line_finish(&line)] = '\0';
}

// ---- the sheets ----

static void sheet_toolchains(void)
{
    sheet_begun(CLI_SHEET_TOOLCHAINS, "sheet.toolchains");
    s_sheet.head[0] = CLI_SHEET_ACT_CHECK;
    s_sheet.head[1] = CLI_SHEET_ACT_TOOLCHAIN_ADD;
    s_sheet.head[2] = CLI_SHEET_ACT_GROUP_ADD;
    s_sheet.head[3] = CLI_SHEET_ACT_IMP_PATH;
    sheet_field("", "sheet.search");
    if (!s_change.out)
    {
        change_begun(CLI_SHEET_ACT_CHECK, "");
    }
    s_sheet.working = 1;
}

static void sheet_plugins(void)
{
    sheet_begun(CLI_SHEET_PLUGINS, "sheet.plugins");
    s_sheet.head[0] = CLI_SHEET_ACT_PLUGINS_FOLDER;
    s_sheet.head[1] = CLI_SHEET_ACT_RELOAD;
    sheet_field("", "sheet.search");
    cli_sheet_rows_plugins(&s_rows);
    sheet_filter();
}

static void sheet_toolchain_add(void)
{
    sheet_begun(CLI_SHEET_TOOLCHAIN_ADD, "sheet.add-toolchain-title");
    sheet_field("sheet.name", "");
    sheet_field("sheet.group", "sheet.group-hint");
    sheet_field("sheet.for", "");
    sheet_field("sheet.programs", "sheet.programs-hint");
    sheet_field("sheet.version-words", "sheet.version-words-hint");
    sheet_field("sheet.install-page", "https://");
    s_sheet.head[0] = CLI_SHEET_ACT_ADD;
    s_sheet.head[1] = CLI_SHEET_ACT_CANCEL;
}

static void sheet_group_add(void)
{
    sheet_begun(CLI_SHEET_GROUP_ADD, "sheet.add-group-title");
    sheet_field("sheet.name", "");
    s_sheet.head[0] = CLI_SHEET_ACT_ADD;
    s_sheet.head[1] = CLI_SHEET_ACT_CANCEL;
}

// The folder that has the folder of the tree, into `folder`, sized for PATH_MAX_LEN: 1, or 0 where no tree is open
static int clone_beside(char *folder)
{
    const char *const root = command_line_root();
    if (root == EMBED_NULL)
    {
        return 0;
    }
    const unsigned long long last =
        EMBED_CALL(text_at_size_classes.back_any, TextAtSizeClassesCfg, .text = root,
                   .at = cellul.len(&(CatenaFinitaCfg){.src = root, .cap = PATH_MAX_LEN}), .set = "/\\");
    VerbaLinea line = {folder, PATH_MAX_LEN, 0ULL};
    mmgr_line_put_n(&line, root, (last > 1ULL) ? (last - 1ULL) : 0ULL);
    return mmgr_line_finish(&line) != 0ULL;
}

static void sheet_clone(void)
{
    sheet_begun(CLI_SHEET_CLONE, "sheet.clone-repository");
    sheet_field("sheet.repository", "https://");
    sheet_field("sheet.in-folder", "");
    sheet_field_text(0u, CLI_GIT_ORIOR);
    char folder[PATH_MAX_LEN];
    // with no tree open, the folder is the home of the reader until they choose one
    s_sheet.elsewhere = !clone_beside(folder);
    if (s_sheet.elsewhere && !EMBED_CALL(cli_git_err_msg_folder.clone_parent, CliGitErrMsgFolderCfg, .folder = folder))
    {
        folder[0] = '\0';
    }
    sheet_field_text(1u, folder);
    s_sheet.head[0] = CLI_SHEET_ACT_CLONE;
    s_sheet.head[1] = CLI_SHEET_ACT_CANCEL;
}

// The preview of the form of a new plugin made again from its fields. The line under the title has why there is none
static void sheet_plugin_read(void)
{
    VerbaLinea why = {s_sheet.line, EMBED_SIZEOF(s_sheet.line), 0ULL};
    s_sheet.ready = cli_sheet_plugin_read(&s_sheet, &why);
    s_sheet.line[s_sheet.ready ? 0ULL : mmgr_line_finish(&why)] = '\0';
}

static void sheet_plugin_new(void)
{
    sheet_begun(CLI_SHEET_PLUGIN_NEW, "sheet.new-plugin");
    sheet_field("sheet.name", "sheet.name-hint");
    sheet_field("sheet.id", "sheet.id-hint");
    sheet_field("sheet.extensions", "sheet.extensions-hint");
    sheet_field("sheet.start-from", "sheet.start-from-hint");
    sheet_field("sheet.line-comment", "sheet.line-comment-hint");
    sheet_field("sheet.block-opens", "sheet.block-opens-hint");
    sheet_field("sheet.block-closes", "sheet.block-closes-hint");
    sheet_field("sheet.keywords", "sheet.keywords-hint");
    sheet_field("sheet.types", "sheet.types-hint");
    sheet_field("sheet.constants", "sheet.constants-hint");
    sheet_field("sheet.quotes", "sheet.quotes-hint");
    s_sheet.head[0] = CLI_SHEET_ACT_CREATE;
    s_sheet.head[1] = CLI_SHEET_ACT_CANCEL;
    sheet_plugin_read();
}

int cli_sheet_command(const CliViewCommandsCfg *args)
{
    static const struct
    {
        const char *name;
        void (*open)(void);
    } s_opens[4] = {{"clone", sheet_clone},
                    {"plugins", sheet_plugins},
                    {"toolchains", sheet_toolchains},
                    {"new-plugin", sheet_plugin_new}};
    // with words, the command runs in the terminal as it does at the command line
    if ((args->count != 0u) && (args->words[0][0] != '\0'))
    {
        return 0;
    }
    for (unsigned int at = 0u; at < 4u; at += 1u)
    {
        if (cellul.eq(&(CatenaFinitaCfg){.src = args->name, .other = s_opens[at].name, .cap = LABEL_MAX_LEN}))
        {
            s_opens[at].open();
            cli_view_commands_over_set(CLI_VIEW_OVER_SHEET);
            *args->ran_out = 1;
            return 1;
        }
    }
    return 0;
}

// ---- the acts ----

// the folder that the picker of the system chose: the clone's, or that of a toolchain
static void sheet_picked(const char *path)
{
    if (s_picked_id[0] == '\0')
    {
        if (s_sheet.kind == CLI_SHEET_CLONE)
        {
            s_sheet.elsewhere = 1;
            sheet_field_text(1u, path);
        }
        return;
    }
    if (change_free())
    {
        change_text(0u, path);
        change_begun(CLI_SHEET_ACT_CHOOSE, s_picked_id);
    }
}

// the picker of the system opened for the toolchain `id`, or for the clone where it is empty
static void sheet_pick(const char *id)
{
    VerbaLinea line = {s_picked_id, EMBED_SIZEOF(s_picked_id), 0ULL};
    mmgr_line_put(&line, id);
    s_picked_id[mmgr_line_finish(&line)] = '\0';
    (void)EMBED_CALL(cli_project_commands.pick, CliProjectCfg, .picked = sheet_picked);
}

// the folder of the reader's plugins opened in the file manager of the system
static void sheet_plugins_folder(void)
{
    char folder[PATH_MAX_LEN];
    char path[PATH_MAX_LEN];
    char why[ERR_MSG_MAX_LEN];
    VerbaLinea err_msg = {why, EMBED_SIZEOF(why), 0ULL};
    VerbaLinea line = {path, EMBED_SIZEOF(path), 0ULL};
    const int home = EMBED_CALL(folder_internal.home_folder, FolderCtx, .folder_out = folder);
    mmgr_line_put(&line, home ? folder : "");
    mmgr_line_put(&line, "/plugins");
    if (!home || (mmgr_line_finish(&line) == 0ULL) ||
        !EMBED_CALL(query_folder_context_internal.folder_init, QueryFolderContextCtx, .folder = path) ||
        !EMBED_CALL(path_err_msg_name_internal.home_reveal, PathErrMsgNameCtx, .path = path, .err_msg = &err_msg))
    {
        sheet_told((mmgr_line_finish(&err_msg) != 0ULL) ? why : command_line_message("sheet.no-plugins-folder"), 1);
    }
}

// the plugins read again, by the command that does it for the whole window
static void sheet_plugins_reloaded(void)
{
    int ran = 0;
    (void)cli_project_commands_command(&(CliViewCommandsCfg){.name = "reload-plugins", .ran_out = &ran});
}

// the plugin of the form written, and read with the others. The line under the title has its folder, or why there is
// none
static void sheet_plugin_created(void)
{
    char why_text[ERR_MSG_MAX_LEN];
    VerbaLinea why = {why_text, EMBED_SIZEOF(why_text), 0ULL};
    VerbaLinea line = {s_sheet.line, EMBED_SIZEOF(s_sheet.line), 0ULL};
    if (!cli_sheet_plugin_created(&s_sheet, s_made, &why))
    {
        why_text[mmgr_line_finish(&why)] = '\0';
        mmgr_line_put(&line, why_text);
        s_sheet.line[mmgr_line_finish(&line)] = '\0';
        return;
    }
    plugins_settings_changed();
    plugins_languages_changed();
    sheet_plugins_reloaded();
    command_line_message_put(&(MessageCfg){.id = "sheet.made",
                                           .out = &line,
                                           .names = (const char *const[]){"folder"},
                                           .values = (const char *const[]){s_made},
                                           .count = 1u});
    s_sheet.line[mmgr_line_finish(&line)] = '\0';
    s_sheet.head[2] = CLI_SHEET_ACT_OPEN_FOLDER;
}

// the folder of the plugin that the form made, opened in the file manager of the system
static void sheet_made_opened(void)
{
    char why[ERR_MSG_MAX_LEN];
    VerbaLinea err_msg = {why, EMBED_SIZEOF(why), 0ULL};
    if (!EMBED_CALL(path_err_msg_name_internal.home_reveal, PathErrMsgNameCtx, .path = s_made, .err_msg = &err_msg))
    {
        sheet_told((mmgr_line_finish(&err_msg) != 0ULL) ? why : command_line_message("sheet.no-plugins-folder"), 1);
    }
}

// the plugins read again, and then their rows
static void sheet_plugins_again(void)
{
    sheet_plugins_reloaded();
    cli_sheet_rows_plugins(&s_rows);
    sheet_filter();
}

// the clone of the sheet begun
static void sheet_clone_begun(void)
{
    char beside[PATH_MAX_LEN];
    const char *const parent = (!s_sheet.elsewhere && clone_beside(beside)) ? beside : s_sheet.field[1].text;
    if (EMBED_CALL(cli_project_commands.clone, CliProjectCfg, .address = s_sheet.field[0].text, .folder = parent))
    {
        s_sheet.cloning = 1;
        s_sheet.stage = "";
        s_sheet.percent = 0u;
    }
}

// the form of the sheet sent: a toolchain or a group added, and the list shown again
static void sheet_added(void)
{
    if (!change_free())
    {
        return;
    }
    if (s_sheet.field[0].length == 0ULL)
    {
        sheet_told(command_line_message("sheet.no-name"), 1);
        return;
    }
    for (unsigned int at = 0u; at < SHEET_ADD_FIELDS; at += 1u)
    {
        change_text(at, (at < s_sheet.fields) ? s_sheet.field[at].text : "");
    }
    change_begun((s_sheet.kind == CLI_SHEET_GROUP_ADD) ? CLI_SHEET_ACT_GROUP_ADD : CLI_SHEET_ACT_ADD, "");
    sheet_toolchains();
}

// an act of the row `row`
static unsigned int sheet_row_act(unsigned int act, const CliSheetRow *row)
{
    if (act == CLI_SHEET_ACT_SWITCH)
    {
        if (EMBED_CALL(plugins_off_table.set, PluginsOffCfg, .id = row->id, .off = (row->mark != CLI_SHEET_MARK_OFF)))
        {
            sheet_plugins_again();
        }
        return CLI_SHEET_STAYS;
    }
    if (act == CLI_SHEET_ACT_CHOOSE)
    {
        sheet_pick(row->id);
        return CLI_SHEET_STAYS;
    }
    if (act == CLI_SHEET_ACT_INSTALL)
    {
        memor.cpy(&(MemoriaCfg){.dst = s_word_id, .src = row->id, .bytes = EMBED_SIZEOF(s_word_id)});
        s_words[0] = "toolchains";
        s_words[1] = "install";
        s_words[2] = s_word_id;
        s_words[3] = EMBED_NULL;
        return CLI_SHEET_COMMAND;
    }
    if (change_free())
    {
        // a group has no id, and its title is its name
        change_text(0u, row->title);
        change_begun(act, row->id);
    }
    return CLI_SHEET_STAYS;
}

unsigned int cli_sheet_act(const CliSheetCfg *args)
{
    switch (args->act)
    {
    case CLI_SHEET_ACT_NONE:
        return CLI_SHEET_STAYS;
    case CLI_SHEET_ACT_CHECK:
    case CLI_SHEET_ACT_IMP_PATH:
        if (change_free())
        {
            change_begun(args->act, "");
        }
        return CLI_SHEET_STAYS;
    case CLI_SHEET_ACT_TOOLCHAIN_ADD:
        sheet_toolchain_add();
        return CLI_SHEET_STAYS;
    case CLI_SHEET_ACT_GROUP_ADD:
        sheet_group_add();
        return CLI_SHEET_STAYS;
    case CLI_SHEET_ACT_PLUGINS_FOLDER:
        sheet_plugins_folder();
        return CLI_SHEET_STAYS;
    case CLI_SHEET_ACT_RELOAD:
        plugins_settings_changed();
        plugins_languages_changed();
        sheet_plugins_again();
        return CLI_SHEET_STAYS;
    case CLI_SHEET_ACT_BESIDE:
        s_sheet.elsewhere = command_line_root() == EMBED_NULL;
        return CLI_SHEET_STAYS;
    case CLI_SHEET_ACT_ELSEWHERE:
        s_sheet.elsewhere = 1;
        s_sheet.focused = 1u;
        return CLI_SHEET_STAYS;
    case CLI_SHEET_ACT_CLONE:
        if (!s_sheet.cloning)
        {
            sheet_clone_begun();
        }
        return CLI_SHEET_STAYS;
    case CLI_SHEET_ACT_ADD:
        sheet_added();
        return CLI_SHEET_STAYS;
    case CLI_SHEET_ACT_CREATE:
        if (s_sheet.ready)
        {
            sheet_plugin_created();
        }
        return CLI_SHEET_STAYS;
    case CLI_SHEET_ACT_REPLACE:
        s_sheet.replace = !s_sheet.replace;
        return CLI_SHEET_STAYS;
    case CLI_SHEET_ACT_OPEN_FOLDER:
        sheet_made_opened();
        return CLI_SHEET_STAYS;
    case CLI_SHEET_ACT_CANCEL:
        if ((s_sheet.kind == CLI_SHEET_TOOLCHAIN_ADD) || (s_sheet.kind == CLI_SHEET_GROUP_ADD))
        {
            sheet_toolchains();
            return CLI_SHEET_STAYS;
        }
        return CLI_SHEET_CLOSES;
    default:
        break;
    }
    // the folder of the clone has the act of a row, and no row
    if ((s_sheet.kind == CLI_SHEET_CLONE) && (args->act == CLI_SHEET_ACT_CHOOSE))
    {
        sheet_pick("");
        return CLI_SHEET_STAYS;
    }
    const CliSheetRow *const row = cli_sheet_row(args->row);
    return (row != EMBED_NULL) ? sheet_row_act(args->act, row) : CLI_SHEET_STAYS;
}

// ---- the fields ----

// what follows a change of a field: the rows that the search lets through, or the preview of a new plugin
static void sheet_field_changed(void)
{
    if (s_sheet.kind == CLI_SHEET_PLUGIN_NEW)
    {
        sheet_plugin_read();
        return;
    }
    sheet_filter();
}

// a notice that the text of `field` is longer than a field can be
static void sheet_field_full(const CliSheetField *field)
{
    char told[ERR_MSG_MAX_LEN];
    VerbaLinea line = {told, EMBED_SIZEOF(told), 0ULL};
    command_line_message_put(&(MessageCfg){.id = "debug-start.field-too-long",
                                           .out = &line,
                                           .names = (const char *const[]){"name"},
                                           .values = (const char *const[]){command_line_message(field->label)},
                                           .count = 1u});
    told[mmgr_line_finish(&line)] = '\0';
    sheet_told(told, 1);
}

void cli_sheet_focus(const CliSheetCfg *args)
{
    s_sheet.focused = (args->at < s_sheet.fields) ? args->at : s_sheet.focused;
}

void cli_sheet_typed(const CliSheetCfg *args)
{
    CliSheetField *const field = &s_sheet.field[s_sheet.focused];
    if ((s_sheet.focused >= s_sheet.fields) || s_sheet.cloning)
    {
        return;
    }
    if (args->length >= (PATH_MAX_LEN - field->length))
    {
        if (s_sheet.kind == CLI_SHEET_PLUGIN_NEW)
        {
            sheet_field_full(field);
            return;
        }
        sheet_told(command_line_message("view-files.path-longer-than-path"), 1);
        return;
    }
    memor.cpy(&(MemoriaCfg){.dst = field->text + field->length, .src = args->text, .bytes = (embed_word)args->length});
    field->length += args->length;
    field->text[field->length] = '\0';
    sheet_field_changed();
}

// the last character of the field with the keys gone
static void sheet_erased(void)
{
    CliSheetField *const field = &s_sheet.field[s_sheet.focused];
    int more = (field->length != 0ULL) && !s_sheet.cloning;
    while (more)
    {
        field->length -= 1ULL;
        more = (field->length != 0ULL) && (((unsigned char)field->text[field->length] & 0xC0u) == 0x80u);
    }
    field->text[field->length] = '\0';
    sheet_field_changed();
}

// the plugin to start from, moved to the next one by its id, or to the one before where `way` is below 0
static void sheet_from_moved(int way)
{
    char next[NAME_MAX_LEN];
    cli_sheet_plugin_next(s_sheet.field[CLI_SHEET_PLUGIN_FROM].text, way, next);
    sheet_field_text(CLI_SHEET_PLUGIN_FROM, next);
    sheet_plugin_read();
}

static int sheet_key_is(const CliSheetCfg *args, const char *name)
{
    return cellul.eq(&(CatenaFinitaCfg){.src = args->name, .other = name, .cap = 32ULL});
}

unsigned int cli_sheet_key(const CliSheetCfg *args)
{
    const int form = (s_sheet.kind == CLI_SHEET_CLONE) || (s_sheet.kind == CLI_SHEET_TOOLCHAIN_ADD) ||
                     (s_sheet.kind == CLI_SHEET_GROUP_ADD) || (s_sheet.kind == CLI_SHEET_PLUGIN_NEW);
    const int from = (s_sheet.kind == CLI_SHEET_PLUGIN_NEW) && (s_sheet.focused == CLI_SHEET_PLUGIN_FROM);
    // the field of the folder shows only while the clone goes elsewhere
    const unsigned int fields = ((s_sheet.kind == CLI_SHEET_CLONE) && !s_sheet.elsewhere) ? 1u : s_sheet.fields;
    if (sheet_key_is(args, "Backspace"))
    {
        sheet_erased();
    }
    else if (from && (sheet_key_is(args, "Down") || sheet_key_is(args, "Up")))
    {
        sheet_from_moved(sheet_key_is(args, "Down") ? 1 : -1);
    }
    else if (sheet_key_is(args, "Tab") && (fields != 0u))
    {
        s_sheet.focused = (s_sheet.focused + 1u) % fields;
    }
    else if (sheet_key_is(args, "Shift+Tab") && (fields != 0u))
    {
        s_sheet.focused = ((s_sheet.focused + fields) - 1u) % fields;
    }
    else if (sheet_key_is(args, "Enter") && form)
    {
        return EMBED_CALL(cli_sheet_act, CliSheetCfg, .act = s_sheet.head[0]);
    }
    else if (sheet_key_is(args, "Escape"))
    {
        return EMBED_CALL(cli_sheet_act, CliSheetCfg, .act = CLI_SHEET_ACT_CANCEL);
    }
    return CLI_SHEET_STAYS;
}

// ---- the step ----

void cli_sheet_closed(void)
{
    if (s_sheet.kind == CLI_SHEET_PLUGIN_NEW)
    {
        cli_sheet_plugin_ended();
    }
    s_sheet.kind = CLI_SHEET_NONE;
    s_sheet.count = 0u;
    s_rows.count = 0u;
}

void cli_sheet_begin(void (*woken)(void))
{
    s_woken = woken;
}

// 1 where the job ended since the last step, with its thread let go
static int job_taken(SheetJob *job)
{
    if (!job->out || (EMBED_ATOMIC_LOAD(&job->ended) == 0u))
    {
        return 0;
    }
    EMBED_CALL(thread_internal.job_waited, ThreadCtx, .thread = &job->thread);
    job->out = 0;
    return 1;
}

// the change and its search taken in, and the search for the versions begun
static void step_changed(void)
{
    if (s_change.failed)
    {
        sheet_told((s_change.told[0] != '\0') ? s_change.told : command_line_message("sheet.change-failed"), 1);
    }
    if (s_sheet.kind == CLI_SHEET_TOOLCHAINS)
    {
        memor.cpy(&(MemoriaCfg){.dst = &s_rows, .src = &s_change.rows, .bytes = EMBED_SIZEOF(s_rows)});
        memor.cpy(&(MemoriaCfg){.dst = s_sheet.line, .src = s_change.line, .bytes = EMBED_SIZEOF(s_sheet.line)});
        cli_sheet_rows_versions(&s_rows, &s_versions.rows);
        sheet_filter();
        if (!s_versions.out)
        {
            s_versions.act = CLI_SHEET_ACT_CHECK;
            s_versions.versions = 1;
            job_begun(&s_versions);
        }
    }
}

// the clone's progress taken in: 1 where it changed
static int step_clone(void)
{
    const CliProjectClone *const clone = cli_project_commands_clone_read();
    const int ended = !clone->out;
    const int changed = ended || (clone->stage != s_sheet.stage) || (clone->percent != s_sheet.percent);
    s_sheet.stage = clone->stage;
    s_sheet.percent = clone->percent;
    if (ended)
    {
        s_sheet.cloning = 0;
        VerbaLinea line = {s_sheet.line, EMBED_SIZEOF(s_sheet.line), 0ULL};
        command_line_message_put(&(MessageCfg){.id = "command-line-clone.cloned-into",
                                               .out = &line,
                                               .names = (const char *const[]){"target"},
                                               .values = (const char *const[]){clone->target},
                                               .count = 1u});
        s_sheet.line[clone->cloned ? mmgr_line_finish(&line) : 0ULL] = '\0';
    }
    return changed;
}

int cli_sheet_step(void)
{
    int changed = 0;
    if (job_taken(&s_change))
    {
        step_changed();
        changed = 1;
    }
    if (job_taken(&s_versions))
    {
        if (s_sheet.kind == CLI_SHEET_TOOLCHAINS)
        {
            cli_sheet_rows_versions(&s_rows, &s_versions.rows);
        }
        changed = 1;
    }
    s_sheet.working = s_change.out || s_versions.out;
    if (s_sheet.cloning)
    {
        changed = step_clone() || changed;
    }
    return changed && (s_sheet.kind != CLI_SHEET_NONE);
}

int cli_sheet_waits(void)
{
    return s_change.out || s_versions.out || s_sheet.cloning;
}

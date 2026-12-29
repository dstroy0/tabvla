// tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
// SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
// save_commands.c: the save of the views to their files, by Save, Save All and auto save, with the settings of the
// three. A save that the reader asks for makes the text ready first. Auto save writes each text as it is
#include "save_commands.h"

#include "tab_commands.h"

#include "../code/line_history.h"
#include "../editor/history.h"
#include "../editor/pages.h"
#include "../editor/pages_taken.h"
#include "../editor/view_paste.h"
#include "../editor/view_tidy.h"
#include "../notebooks/notebook_cells.h"
#include "../preview/preview.h"
#include "../toolchains/format.h"

#include "base/system_calls/system_calls.h"
#include "../../../../includes/develop/editor/view.h"
#include "program/command_line/command_line.h"
#include "text/document/document.h"
#include "text/messages/messages.h"
#include "text/text.h"
#include "embed_atomic.h"

// the milliseconds between two looks at a save that goes on
#define SAVE_GOING_MS 15ULL

static CliSaveSettings s_settings = {.autosave_ms = CLI_SAVE_REST_MS};

// whether a save ran that the view did not draw yet
static int s_saved;

// The saves that go on, at most this many. Each has the key of its view, and the tree and the path that Local History
// keeps the file under. The worker reads the two while the save goes on, and the place stays taken until its end.
//
// A second save of a view can begin while the worker still has the first. The ranges of the two thus take turns, and
// the begin of the second waits for the end of the first
#define SAVE_GOING_MAX 8u
typedef struct SaveGoing SaveGoing;
typedef struct
{
    const SaveGoing *going;
    CliHistorySpill spill;
} SaveRanges;
struct SaveGoing
{
    int taken;
    unsigned int turn;
    SaveRanges ranges[2];
    char key[NAME_MAX_LEN];
    char root[PATH_MAX_LEN];
    char relative[PATH_MAX_LEN];
};
static SaveGoing s_going[SAVE_GOING_MAX];

static int save_is(const char *one, const char *other)
{
    return cellul.eq(&(CatenaFinitaCfg){.src = one, .other = other, .cap = LABEL_MAX_LEN});
}

void cli_save_commands_begin(void)
{
    s_settings = (CliSaveSettings){.autosave_ms = CLI_SAVE_REST_MS, .edited_ms = s_settings.edited_ms};
}

const CliSaveSettings *cli_save_commands_settings(void)
{
    return &s_settings;
}

// the rest that the text `value` gives in whole seconds, in milliseconds. A text that is no number, or 0, gives the
// rest of no setting
static unsigned long long save_rest(const char *value)
{
    const unsigned long long size =
        (value != EMBED_NULL) ? cellul.len(&(CatenaFinitaCfg){.src = value, .cap = 32ULL}) : 0ULL;
    unsigned long long end = 0ULL;
    const unsigned long long seconds = (size != 0ULL) ? EMBED_CALL(text_at_size.number, TextAtSizeCfg, .text = value,
                                                                   .at = 0ULL, .size = size, .end = &end)
                                                      : 0ULL;
    const int given = (size != 0ULL) && (end == size) && (seconds != 0ULL) && (seconds < (1ULL << 32u));
    return given ? seconds * 1000ULL : CLI_SAVE_REST_MS;
}

int cli_save_commands_setting(const char *key, const char *value)
{
    if (save_is(key, "auto-save-delay"))
    {
        s_settings.autosave_ms = save_rest(value);
        return 1;
    }
    int *const setting = save_is(key, "autosave")         ? &s_settings.autosave
                         : save_is(key, "format-on-save") ? &s_settings.format_on_save
                         : save_is(key, "trim")           ? &s_settings.trim
                         : save_is(key, "final-newline")  ? &s_settings.final_newline
                                                          : EMBED_NULL;
    if (setting == EMBED_NULL)
    {
        return 0;
    }
    *setting = (value != EMBED_NULL) && (save_is(value, "true") || save_is(value, "on"));
    return 1;
}

// whether a paste went on at the last step
static int s_pasting;

// whether a worker kept a text for undo as the last step looked
static int s_taking;
// whether a worker searches a text, as of the last step
static int s_seeking;

// the text of `err_msg`, or the text `other` where it has none, as the notice of a refusal. Always 0
static int save_refused(VerbaLinea *err_msg, const char *why, const char *other)
{
    const int said = mmgr_line_finish(err_msg) != 0ULL;
    notice_post(&(NoticesCfg){.text = said ? why : other, .failed = 1});
    return 0;
}

// The text of the model written over the whole text of the view under the key `context`, as one step that undo takes
// back. The replacement goes from the first line to the end of the last line
static void save_notebook_put(const EachTextLengthCfg *args)
{
    const char *const key = args->context;
    DocumentMarks marks;
    if (!document_marks(key, &marks))
    {
        return;
    }
    const unsigned long long last = (marks.lines > 0ULL) ? marks.lines - 1ULL : 0ULL;
    unsigned long long units = 0ULL;
    (void)EMBED_CALL(document_line.line_units, DocumentLineUnitsCfg, .key = key, .line = last, .count = &units,
                     .dst = EMBED_NULL, .capacity = 0ULL, .from = 0ULL);
    char why[ERR_MSG_MAX_LEN];
    VerbaLinea err_msg = {why, EMBED_SIZEOF(why), 0ULL};
    (void)EMBED_CALL(view_input_table.input, ViewInputCfg, .key = key,
                     .input = &(ViewInput){.type = VIEW_REPLACE,
                                           .text = args->text,
                                           .length = args->length,
                                           .from = (Position){0ULL, 0ULL},
                                           .to = (Position){last, units}},
                     .err_msg = &err_msg);
}

int cli_save_commands_notebook(const char *key)
{
    if (!EMBED_CALL(cli_notebook_cells_save.dirty, CliNotebookCellsSaveCfg, .key = key))
    {
        return 1;
    }
    char why[ERR_MSG_MAX_LEN];
    VerbaLinea err_msg = {why, EMBED_SIZEOF(why), 0ULL};
    // the key of the view outlives the call, as the callback reads it as its context
    return EMBED_CALL(cli_notebook_cells_save.save, CliNotebookCellsSaveCfg, .key = key, .err_msg = &err_msg,
                      .each = save_notebook_put, .context = (void *)(embed_word)key) ||
           save_refused(&err_msg, why, key);
}

int cli_save_commands_format(void)
{
    char key[NAME_MAX_LEN];
    char relative[PATH_MAX_LEN];
    char language[NAME_MAX_LEN];
    char why[ERR_MSG_MAX_LEN];
    VerbaLinea err_msg = {why, EMBED_SIZEOF(why), 0ULL};
    const char *const root = command_line_root();
    const int displayed = editor_view_displayed();
    // the view on display is among the views where it is not negative
    if ((displayed < 0) || (root == EMBED_NULL) ||
        !editor_view_key(&(ViewAtCfg){.at = (unsigned int)displayed, .key_out = key}) ||
        !view_path_at(&(ViewAtCfg){.at = (unsigned int)displayed, .path_out = relative}))
    {
        return save_refused(&err_msg, why, command_line_message("window-notice.cannot-format"));
    }
    if (!EMBED_CALL(cli_format_table.language_get, CliFormatCfg, .path = relative, .id = language))
    {
        command_line_message_put(&(MessageCfg){.id = "command-line-files.no-formatter",
                                               .out = &err_msg,
                                               .names = (const char *const[]){"file"},
                                               .values = (const char *const[]){relative},
                                               .count = 1u});
        return save_refused(&err_msg, why, command_line_message("window-notice.cannot-format"));
    }
    char full[PATH_MAX_LEN];
    EMBED_CALL(root_internal.full, JupyterRootCtx, .root = root, .relative = relative, .joined = full);
    return EMBED_CALL(cli_view_format_table.format, CliViewFormatCfg, .key = key, .full = full, .language = language,
                      .err_msg = &err_msg) ||
           save_refused(&err_msg, why, command_line_message("window-notice.cannot-format"));
}

// The text of the view under `key` made ready for the file `full` as the settings ask. A failure goes to a notice, and
// the save goes on. In Markdown two spaces at the end of a line break the line, and thus they stay
static void save_tidy(const char *key, const char *full)
{
    char language[NAME_MAX_LEN];
    char program[NAME_MAX_LEN];
    char why[ERR_MSG_MAX_LEN];
    VerbaLinea err_msg = {why, EMBED_SIZEOF(why), 0ULL};
    const int known = EMBED_CALL(cli_format_table.language_get, CliFormatCfg, .path = full, .id = language);
    if (s_settings.format_on_save && known &&
        EMBED_CALL(cli_format_language.program_get, CliFormatLanguageCfg, .language = language, .program = program) &&
        !EMBED_CALL(cli_view_format_table.format, CliViewFormatCfg, .key = key, .full = full, .language = language,
                    .err_msg = &err_msg))
    {
        (void)save_refused(&err_msg, why, command_line_message("window-notice.cannot-format"));
        err_msg.at = 0ULL;
    }
    const int trim = s_settings.trim && !(known && save_is(language, "markdown"));
    if ((trim || s_settings.final_newline) &&
        !EMBED_CALL(cli_view_tidy_table.tidy, CliViewTidyCfg, .key = key, .trim = trim,
                    .final_newline = s_settings.final_newline, .err_msg = &err_msg))
    {
        (void)save_refused(&err_msg, why, command_line_message("window-notice.cannot-clean-up"));
    }
}

// a range of the save for Local History, on the worker of the save
static void save_history_taken(const FilePageTakenCfg *args)
{
    // Explicit cast reads the context as the ranges of the save
    SaveRanges *const ranges = (SaveRanges *)args->context;
    EMBED_CALL(cli_history_taken, CliHistoryFileCfg, .root = ranges->going->root, .path = ranges->going->relative,
               .spill = &ranges->spill, .span = &args->span);
}

// the save for Local History, on the worker of the save, which has the file before the save and the one after it
static void save_history_kept(const ViewWrittenCfg *args)
{
    // Explicit cast reads the context as the ranges of the save
    SaveRanges *const ranges = (SaveRanges *)args->context;
    (void)EMBED_CALL(cli_history_paged_kept, CliHistoryFileCfg, .root = ranges->going->root,
                     .path = ranges->going->relative, .save = args, .spill = &ranges->spill);
}

// The place of the next save of the view under `key`, with no range in its turn. EMBED_NULL where each place has a save
// that goes on
static SaveGoing *save_going_of(const char *key, const char *relative, const char *root)
{
    SaveGoing *going = EMBED_NULL;
    for (unsigned int at = 0u; at < SAVE_GOING_MAX; at += 1u)
    {
        // a second save of the view takes the place of the first, which the begin ends
        const int same = s_going[at].taken &&
                         cellul.eq(&(CatenaFinitaCfg){.src = s_going[at].key, .other = key, .cap = NAME_MAX_LEN});
        going = (same || (!s_going[at].taken && (going == EMBED_NULL))) ? &s_going[at] : going;
        if (same)
        {
            break;
        }
    }
    if (going == EMBED_NULL)
    {
        return EMBED_NULL;
    }
    if (!going->taken)
    {
        (void)cellul.copy(&(CatenaFinitaCfg){.dst = going->key, .src = key, .cap = NAME_MAX_LEN});
        (void)cellul.copy(&(CatenaFinitaCfg){.dst = going->root, .src = root, .cap = PATH_MAX_LEN});
        (void)cellul.copy(&(CatenaFinitaCfg){.dst = going->relative, .src = relative, .cap = PATH_MAX_LEN});
    }
    going->turn = 1u - going->turn;
    SaveRanges *const ranges = &going->ranges[going->turn];
    ranges->going = going;
    ranges->spill.used = 0u;
    ranges->spill.begun = 0;
    ranges->spill.failed = 0;
    return going;
}

// The save of the view under `key` begun on a worker, where its text has such a save and a place is free. The answer is
// VIEW_SAVE_NONE where the caller saves the view itself
static ViewSaveState save_begun(SaveGoing *going, VerbaLinea *err_msg)
{
    const ViewSaveState state =
        EMBED_CALL(view_save_table.begin, ViewSaveCfg, .key = going->key, .err_msg = err_msg,
                   .written = save_history_kept, .taken = save_history_taken, .context = &going->ranges[going->turn]);
    going->taken = state == VIEW_SAVE_GOES_ON;
    return state;
}

// ---- the files that change on the disk ----

// the marks of the watch's thread, the marks that the last step saw, and what opens a file again
static embed_atomic_u32 s_disk_marks;
static unsigned int s_disk_seen;

// A file that grows has its new lines read alone. Any other change of a paged text reads the index of the whole file
// anew. A program that changes the file all the time would stop each index with the next one, and none would end. The
// step thus lets an index end. It then rests SAVE_DISK_REST times as long as that took
#define SAVE_DISK_REST 4ULL
static int s_disk_index;
static int s_disk_waits;
static unsigned long long s_disk_step_ms;
static unsigned long long s_disk_begun_ms;
static unsigned long long s_disk_rest_ms;
static void (*s_file_reread)(void *context, const char *path);

void cli_save_commands_disk_changed(void)
{
    (void)EMBED_CALL(embed_atomic_u32_table.fetch_add, EmbedAtomicU32FetchAddCfg, .word = &s_disk_marks, .value = 1u);
}

void cli_save_commands_reread(void (*file_reread)(void *context, const char *path))
{
    s_file_reread = file_reread;
}

// the mark of the file of a view kept as its save left it
static void save_marked(const char *key, const char *root, const char *relative)
{
    char full[PATH_MAX_LEN];
    unsigned long long mark = 0ULL;
    EMBED_CALL(root_internal.full, JupyterRootCtx, .root = root, .relative = relative, .joined = full);
    if (file_saving_mark(full, &mark))
    {
        (void)view_disk_mark(&(ViewDiskCfg){.key = key, .mark = mark});
    }
}

// The file of the view `at` read on the disk, and its change put into the view. The view and its file are then one, or
// they are apart: SAVE_DISK_APART, and SAVE_DISK_TOLD where the notice of it went out before
#define SAVE_DISK_ONE 0u
#define SAVE_DISK_APART 1u
#define SAVE_DISK_TOLD 2u
static unsigned int save_disk(unsigned int at)
{
    char key[NAME_MAX_LEN];
    char relative[PATH_MAX_LEN];
    char full[PATH_MAX_LEN];
    char why[ERR_MSG_MAX_LEN];
    VerbaLinea err_msg = {why, EMBED_SIZEOF(why), 0ULL};
    unsigned long long mark = 0ULL;
    const char *const root = command_line_root();
    if (command_line_remote() || (root == EMBED_NULL) || !editor_view_key(&(ViewAtCfg){.at = at, .key_out = key}) ||
        !view_path_at(&(ViewAtCfg){.at = at, .path_out = relative}))
    {
        return SAVE_DISK_ONE;
    }
    EMBED_CALL(root_internal.full, JupyterRootCtx, .root = root, .relative = relative, .joined = full);
    for (unsigned int going = 0u; going < SAVE_GOING_MAX; going += 1u)
    {
        if (s_going[going].taken && save_is(s_going[going].key, key))
        {
            // the end of the save keeps the mark of its own file
            return SAVE_DISK_ONE;
        }
    }
    if (!file_saving_mark(full, &mark))
    {
        return SAVE_DISK_ONE;
    }
    const unsigned long long before = view_disk_mark(&(ViewDiskCfg){.key = key, .mark = mark});
    if ((before == mark) || (before == 0ULL))
    {
        return SAVE_DISK_ONE;
    }
    const ViewDisk taken = (before == VIEW_DISK_MARK_APART)
                               ? VIEW_DISK_APART
                               : view_disk_take(&(ViewDiskCfg){.key = key, .full = full, .err_msg = &err_msg});
    if (taken == VIEW_DISK_APART)
    {
        (void)view_disk_mark(&(ViewDiskCfg){.key = key, .mark = VIEW_DISK_MARK_APART});
        if (before == VIEW_DISK_MARK_APART)
        {
            return SAVE_DISK_TOLD;
        }
        char text[PATH_MAX_LEN + NAME_MAX_LEN];
        VerbaLinea line = {text, EMBED_SIZEOF(text), 0ULL};
        command_line_message_put(&(MessageCfg){.id = "window-notice.file-changed-apart",
                                               .out = &line,
                                               .names = (const char *const[]){"path"},
                                               .values = (const char *const[]){relative},
                                               .count = 1u});
        (void)mmgr_line_finish(&line);
        notice_post(&(NoticesCfg){.text = text, .failed = 1});
        return SAVE_DISK_APART;
    }
    if (taken == VIEW_DISK_REREAD)
    {
        s_disk_index = 1;
        s_disk_begun_ms = s_disk_step_ms;
    }
    if ((taken == VIEW_DISK_REREAD) && !view_file_reread(&(ViewAtCfg){.at = at, .root = root}) &&
        (s_file_reread != EMBED_NULL))
    {
        s_file_reread(EMBED_NULL, relative);
    }
    s_saved = s_saved || (taken != VIEW_DISK_SAME);
    return SAVE_DISK_ONE;
}

// whether the view `at` has a paged text, and into `whole` whether its index is whole
static int save_paged(unsigned int at, int *whole)
{
    char key[NAME_MAX_LEN];
    unsigned long long lines = 0ULL;
    *whole = 1;
    return editor_view_key(&(ViewAtCfg){.at = at, .key_out = key}) &&
           EMBED_CALL(cli_pages.count, CliPagesCfg, .key = key, .lines = &lines, .whole = whole);
}

// each view whose file changed since the last step, and a paged one where no index goes on and the rest is over
static void save_disk_step(unsigned long long now_ms)
{
    s_disk_step_ms = now_ms;
    int whole = 1;
    if (s_disk_index)
    {
        int reads = 0;
        for (unsigned int at = 0u; at < editor_view_count(); at += 1u)
        {
            reads = reads || (save_paged(at, &whole) && !whole);
        }
        if (!reads)
        {
            s_disk_index = 0;
            s_disk_rest_ms = now_ms + (SAVE_DISK_REST * (now_ms - s_disk_begun_ms));
        }
    }
    const int rests = s_disk_index || (now_ms < s_disk_rest_ms);
    const unsigned int marks = EMBED_CALL(embed_atomic_u32_table.load, EmbedAtomicU32LoadCfg, .word = &s_disk_marks);
    if ((marks == s_disk_seen) && (!s_disk_waits || rests))
    {
        return;
    }
    s_disk_seen = marks;
    s_disk_waits = 0;
    for (unsigned int at = 0u; at < editor_view_count(); at += 1u)
    {
        // an index that goes on gets the bytes that its file has at its end, and a new read would stop it
        if (save_paged(at, &whole) && (rests || !whole))
        {
            s_disk_waits = 1;
            continue;
        }
        (void)save_disk(at);
    }
}

// The saves that go on looked at, and each that ended told. `waits` waits for the end of each
static void save_going_step(int waits)
{
    for (unsigned int at = 0u; at < SAVE_GOING_MAX; at += 1u)
    {
        SaveGoing *const going = &s_going[at];
        char why[ERR_MSG_MAX_LEN];
        VerbaLinea err_msg = {why, EMBED_SIZEOF(why), 0ULL};
        ViewSaveState state =
            going->taken ? EMBED_CALL(view_save_table.state, ViewSaveCfg, .key = going->key, .err_msg = &err_msg)
                         : VIEW_SAVE_GOES_ON;
        while (waits && going->taken && (state == VIEW_SAVE_GOES_ON))
        {
            EMBED_CALL(query_milliseconds_internal.pause, QueryMillisecondsCtx, .milliseconds = 1u);
            state = EMBED_CALL(view_save_table.state, ViewSaveCfg, .key = going->key, .err_msg = &err_msg);
        }
        if (state == VIEW_SAVE_GOES_ON)
        {
            continue;
        }
        going->taken = 0;
        // a save that the disk refused left its ranges there
        cli_history_spill_ended(&going->ranges[going->turn].spill);
        s_saved = 1;
        // Git Blame reads the saved file again at the next step
        cli_line_history_stale();
        if (state == VIEW_SAVE_DONE)
        {
            save_marked(going->key, going->root, going->relative);
            command_line_notices_break();
        }
        else if (state == VIEW_SAVE_REFUSED)
        {
            (void)save_refused(&err_msg, why, command_line_message("window-notice.cannot-save-file"));
        }
    }
}

void cli_save_commands_ended(void)
{
    save_going_step(1);
}

unsigned long long cli_save_commands_due_ms(unsigned long long now_ms)
{
    // a change on the disk that no step saw yet is due at once
    if (EMBED_CALL(embed_atomic_u32_table.load, EmbedAtomicU32LoadCfg, .word = &s_disk_marks) != s_disk_seen)
    {
        return now_ms;
    }
    int goes_on = (s_disk_waits && (now_ms >= s_disk_rest_ms)) || s_pasting || (view_paste_going() != 0ULL) ||
                  s_taking || s_seeking || pages_taken_reads(EMBED_NULL);
    for (unsigned int at = 0u; at < SAVE_GOING_MAX; at += 1u)
    {
        goes_on = goes_on || s_going[at].taken;
    }
    if (goes_on)
    {
        return now_ms + SAVE_GOING_MS;
    }
    // auto save that waits for a refused text has no time to wake for
    const int saves = s_settings.autosave && (s_settings.edited_ms != 0ULL) && !pages_taken_unwritten();
    const unsigned long long saves_ms = saves ? (s_settings.edited_ms + s_settings.autosave_ms) : 0ULL;
    const int rests = s_disk_waits && (!saves || (s_disk_rest_ms < saves_ms));
    return rests ? s_disk_rest_ms : saves_ms;
}

// The view `at` written to its file, whose close then waits no more. Local History keeps the file as it is before the
// write and after it. A save is a break for the notices in the queue. Without `waits`, a paged text goes to a worker,
// and a later step tells its end. 1, or 0 with a notice where the write fails
static int save_view(unsigned int at, int rested, int waits)
{
    char key[NAME_MAX_LEN];
    char relative[PATH_MAX_LEN];
    const char *const root = command_line_root();
    if (!editor_view_key(&(ViewAtCfg){.at = at, .key_out = key}) ||
        !view_path_at(&(ViewAtCfg){.at = at, .path_out = relative}) || (root == EMBED_NULL) ||
        (EMBED_CALL(cli_preview.type, CliPreviewCfg, .path = relative) == CLI_PREVIEW_PDF))
    {
        // a PDF file shows its pages, and its view has no text to save
        return 1;
    }
    // A change on the disk goes into the view before the save. The save that finds the two apart does not write. The
    // next one that the reader asks for writes over the file
    const unsigned int disk = save_disk(at);
    if ((disk == SAVE_DISK_APART) || (rested && (disk == SAVE_DISK_TOLD)))
    {
        return rested;
    }
    s_saved = 1;
    // Git Blame reads the saved file again at the next step
    cli_line_history_stale();
    char full[PATH_MAX_LEN];
    EMBED_CALL(root_internal.full, JupyterRootCtx, .root = root, .relative = relative, .joined = full);
    view_closing_set(&(ViewAtCfg){.at = at, .closing = 0});
    // the text of an open notebook goes into the view first, and a text that cannot go stops the save
    if (!cli_save_commands_notebook(key))
    {
        return 0;
    }
    if (!rested)
    {
        save_tidy(key, full);
    }
    char why[ERR_MSG_MAX_LEN];
    VerbaLinea err_msg = {why, EMBED_SIZEOF(why), 0ULL};
    SaveGoing *const going = save_going_of(key, relative, root);
    const ViewSaveState begun = (waits || (going == EMBED_NULL)) ? VIEW_SAVE_NONE : save_begun(going, &err_msg);
    if (begun != VIEW_SAVE_NONE)
    {
        return (begun != VIEW_SAVE_REFUSED) ||
               save_refused(&err_msg, why, command_line_message("window-notice.cannot-save-file"));
    }
    // a paged text gives its ranges to Local History, and a short file has a copy on the disk until its save ends
    DocumentMarks marks;
    const int paged = document_marks(key, &marks) && marks.paged;
    const CliHistoryFileCfg history = {.root = root, .path = relative, .before = &(CliHistoryBefore){.there = 0}};
    if (!paged)
    {
        (void)cli_history_before_taken(&history);
    }
    SaveRanges *const ranges = (going != EMBED_NULL) ? &going->ranges[going->turn] : EMBED_NULL;
    const int written =
        EMBED_CALL(view_save_table.save, ViewSaveCfg, .key = key, .full = full, .err_msg = &err_msg,
                   .written = (ranges != EMBED_NULL) ? save_history_kept : EMBED_NULL,
                   .taken = (ranges != EMBED_NULL) ? save_history_taken : EMBED_NULL, .context = ranges);
    if (written)
    {
        save_marked(key, root, relative);
        command_line_notices_break();
        // a history that cannot keep the save does not fail it
        (void)cli_history_short_kept(&history);
    }
    cli_history_before_gone(history.before);
    if (ranges != EMBED_NULL)
    {
        cli_history_spill_ended(&ranges->spill);
    }
    return written || save_refused(&err_msg, why, command_line_message("window-notice.cannot-save-file"));
}

// each view with changes not saved, saved as save_view does
static int save_changed(int rested, int waits)
{
    const unsigned int count = editor_view_count();
    char key[NAME_MAX_LEN];
    int done = 1;
    for (unsigned int at = 0u; at < count; at += 1u)
    {
        if (editor_view_key(&(ViewAtCfg){.at = at, .key_out = key}) && cli_tab_commands_changed(key) &&
            !save_view(at, rested, waits))
        {
            done = 0;
        }
    }
    return done;
}

int cli_save_commands_all(int rested)
{
    return save_changed(rested, 1);
}

void cli_save_commands_edited(unsigned long long now_ms)
{
    s_settings.edited_ms = now_ms;
}

// The paste that goes on looked at, and put into its text where it ended. The same for the texts that workers keep for
// undo. A notice tells why one did not go in
static void paste_going_step(unsigned long long now_ms)
{
    const int pasted = s_pasting || (view_paste_going() != 0ULL);
    char why[ERR_MSG_MAX_LEN];
    VerbaLinea err_msg = {why, EMBED_SIZEOF(why), 0ULL};
    s_pasting = view_paste_step(&err_msg);
    if (pasted && !s_pasting)
    {
        // the rest of auto save starts as the text changes
        cli_save_commands_edited(now_ms);
    }
    s_taking = view_taken_step(&err_msg);
    int edited = 0;
    s_seeking = view_sought_step(&err_msg, &edited);
    if (edited)
    {
        cli_save_commands_edited(now_ms);
    }
    if (mmgr_line_finish(&err_msg) != 0ULL)
    {
        notice_post(&(NoticesCfg){.text = why, .failed = 1});
    }
}

void cli_save_commands_step(unsigned long long now_ms)
{
    paste_going_step(now_ms);
    save_going_step(0);
    save_disk_step(now_ms);
    if (s_settings.autosave && (s_settings.edited_ms != 0ULL) && !pages_taken_unwritten() &&
        ((now_ms - s_settings.edited_ms) >= s_settings.autosave_ms))
    {
        s_settings.edited_ms = 0ULL;
        (void)save_changed(1, 0);
    }
}

void cli_save_commands_left(void)
{
    if (s_settings.autosave && !pages_taken_unwritten())
    {
        s_settings.edited_ms = 0ULL;
        (void)save_changed(0, 0);
    }
}

int cli_save_commands_saved_taken(void)
{
    const int saved = s_saved;
    s_saved = 0;
    return saved;
}

int cli_save_commands_command(const CliViewCommandsCfg *args)
{
    if (save_is(args->name, "save-all"))
    {
        *args->ran_out = save_changed(0, 0);
        return 1;
    }
    if (!save_is(args->name, "save"))
    {
        return 0;
    }
    // the view on display is among the views where it is not negative
    const int displayed = editor_view_displayed();
    if (displayed < 0)
    {
        notice_post(&(NoticesCfg){.text = command_line_message("editor.no-file"), .failed = 1});
        *args->ran_out = 0;
        return 1;
    }
    *args->ran_out = save_view((unsigned int)displayed, 0, 0);
    return 1;
}

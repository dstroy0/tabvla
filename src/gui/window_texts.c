// tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
// SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
// window_texts.c: the calls of window_texts.h, with the steps that only they take
#include "window_texts.h"
#include "base/arith/arith.h"
#include "base/callback_cfg/callback_cfg.h"
#include "base/pool/pool.h"
#include "base/system_calls/command_line_base.h"
#include "base/system_calls/command_line_base_calls.h"
#include "tabvla/develop/debug/debug_pane.h"
#include "tabvla/develop/install/install.h"
#include "tabvla/develop/runner/job_runs.h"
#include "formats/png/png.h"
#include "graphics/font/font_input.h"
#include "network/comms/comms.h"
#include "../cli/command_line/command_line_entry.h"
#include "program/command_line/reader_menus.h"
#include "program/command_line/saved_setting.h"
#include "program/machine/overseer.h"
#include "program/machine/reach.h"
#include "program/machine/report.h"
#include "program/machine/settings.h"
#include "program/machine/state.h"
#include "../cli/plugins/plugins_calls.h"
#include "../cli/editor/document_calls.h"
#include "text/json_tree/json_tree.h"
#include "text/messages/messages.h"
#include "text/reply.h"
#include "text/text.h"
#include "window/backdrop.h"
#include "window/controls.h"
#include "window/faces.h"
#include "window/lights.h"
#include "window/pages.h"
#include "window/top_menu.h"
#include "window/window_ground.h"
#include "../cli/builds/builds.h"
#include "../cli/builds/maven.h"
#include "../cli/builds/maven_internal.h"
#include "../cli/code/crumbs.h"
#include "../cli/code/diff_view.h"
#include "../cli/code/forge_comments.h"
#include "../cli/code/git.h"
#include "../cli/code/line_history.h"
#include "../cli/code/merge_view.h"
#include "../cli/code/references.h"
#include "../cli/code/review.h"
#include "../cli/code/review_comments.h"
#include "../cli/command_line/command_job.h"
#include "../cli/command_line/pane_commands.h"
#include "../cli/command_line/view_commands.h"
#include "../cli/command_line/view_opens.h"
#include "../cli/command_line/view_switches.h"
#include "../cli/comms/link.h"
#include "../cli/comms/macro.h"
#include "../cli/comms/sessions.h"
#include "../cli/databases/db_grid.h"
#include "../cli/databases/db_pane.h"
#include "../cli/debug/breakpoints.h"
#include "../cli/debug/profile_pane.h"
#include "../cli/deploy/containers_pane.h"
#include "../cli/editor/bookmarks.h"
#include "../cli/editor/code_page.h"
#include "../cli/editor/definitions.h"
#include "../cli/editor/document_changes.h"
#include "../cli/editor/files.h"
#include "../cli/editor/history.h"
#include "../cli/editor/marks.h"
#include "../cli/editor/view_edits.h"
#include "../cli/editor/view_tidy.h"
#include "../cli/machine/settings_sync.h"
#include "../cli/machine/trust.h"
#include "../cli/notebooks/notebook_cells.h"
#include "../cli/notebooks/notebook_edit.h"
#include "../cli/notebooks/notebook_kernel.h"
#include "../cli/plugins/templates.h"
#include "../cli/preview/latex_export.h"
#include "../cli/preview/preview.h"
#include "../cli/remote/remote_views.h"
#include "../cli/runs/qry.h"
#include "../cli/scripts/scripts.h"
#include "../cli/tests/testing.h"
#include "../cli/toolchains/format.h"
#include "change_peek.h"
#include "changes.h"
#include "comms.h"
#include "crumbs.h"
#include "dbgrid.h"
#include "definitions.h"
#include "diffview.h"
#include "explorer.h"
#include "git.h"
#include "gutter.h"
#include "mergeview.h"
#include "notebook.h"
#include "plugin_panels.h"
#include "preview.h"
#include "printform.h"
#include "quick.h"
#include "reader_bar.h"
#include "reference_peek.h"
#include "reviewview.h"
#include "run.h"
#include "runs.h"
#include "search.h"
#include "structure.h"
#include "window.h"
#include "window_internal.h"

static void window_joined_notice(const GuiWindowCtx *args);

// whether `name` is `key`
int window_is(const GuiWindowCtx *args)
{
    return cellul.eq(&(CatenaFinitaCfg){.src = args->name, .other = args->key, .cap = LABEL_MAX_LEN});
}

unsigned int window_words_split(const GuiWindowCtx *args)
{
    VerbaLinea line = {args->value_out, PATH_MAX_LEN, 0ULL};
    mmgr_line_put(&line, args->name);
    const unsigned long long length = mmgr_line_finish(&line);
    char *const end = args->value_out + length;
    char *word = args->value_out;
    unsigned int count = 0u;
    while ((word < end) && (count < GUI_WINDOW_WORDS))
    {
        // The word lies inside the copy, and the search stops at the copy's end. The call takes the byte found as its
        // offset from the word, which the call may write
        const char *const found = cellul.chr(&(CatenaFinitaCfg){
            .src = word, .cap = (unsigned long long)(end - word), .byte = (unsigned char)args->byte});
        char *const stop = (found != EMBED_NULL) ? (word + (found - word)) : end;
        *stop = '\0';
        if (stop != word)
        {
            args->words_out[count] = word;
            count += 1u;
        }
        word = stop + 1;
    }
    return count;
}

// a notice of the message with the ID `key`, with `name` in its place {name}. The notice is a failure where `on` is 1
static void window_joined_notice(const GuiWindowCtx *args)
{
    char said[ERR_MSG_MAX_LEN + 256u];
    VerbaLinea line = {said, EMBED_SIZEOF(said), 0ULL};
    command_line_message_put(&(MessageCfg){.id = args->key,
                                           .out = &line,
                                           .names = (const char *const[]){"name"},
                                           .values = (const char *const[]){args->name},
                                           .count = 1u});
    (void)mmgr_line_finish(&line);
    notice_post(&(NoticesCfg){.text = said, .failed = args->on});
}

// a notice of the failure with the message ID `key`, with why, `name`, in its place {name}
void window_failed_notice(const GuiWindowCtx *args)
{
    EMBED_CALL(window_joined_notice, GuiWindowCtx, .key = args->key, .name = args->name, .on = 1);
}

// whether `name` is among `count` names
int window_name_among(const GuiWindowCtx *args)
{
    for (unsigned int at = 0u; at < args->count; at += 1u)
    {
        if (cellul.eq(&(CatenaFinitaCfg){.src = args->name, .other = args->words[at], .cap = LABEL_MAX_LEN}))
        {
            return 1;
        }
    }
    return 0;
}

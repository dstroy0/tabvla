// tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
// SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
// window_internal.h: what the files of the window share. It holds the defines and the types of the window. It also
// holds the state that two files read, and the calls that one file makes into another (window.c)
#ifndef GUI_WINDOW_INTERNAL_H
#define GUI_WINDOW_INTERNAL_H
#include "base/arith/arith.h"
#include "base/callback_cfg/callback_cfg.h"
#include "base/pool/pool.h"
#include "base/system_calls/command_line_base.h"
#include "tabvla/develop/debug/debug_pane.h"
#include "tabvla/develop/install/install.h"
#include "tabvla/develop/runner/job_runs.h"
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
#include "text/text.h"
#include "window/controls.h"
#include "window/faces.h"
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
#include "../cli/command_line/column_input.h"
#include "../cli/command_line/command_job.h"
#include "../cli/command_line/compare_commands.h"
#include "../cli/command_line/cursor_commands.h"
#include "../cli/command_line/debug_commands.h"
#include "../cli/command_line/door_commands.h"
#include "../cli/command_line/file_commands.h"
#include "../cli/command_line/history_commands.h"
#include "../cli/command_line/item_commands.h"
#include "../cli/command_line/line_commands.h"
#include "../cli/command_line/macro_commands.h"
#include "../cli/command_line/notebook_commands.h"
#include "../cli/command_line/pane_commands.h"
#include "../cli/command_line/place_commands.h"
#include "../cli/command_line/project_commands.h"
#include "../cli/command_line/save_commands.h"
#include "../cli/command_line/split_commands.h"
#include "../cli/command_line/symbol_commands.h"
#include "../cli/command_line/tab_commands.h"
#include "../cli/command_line/theme_commands.h"
#include "../cli/command_line/tool_commands.h"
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
#include "../cli/editor/change_shown.h"
#include "../cli/editor/files.h"
#include "../cli/editor/history.h"
#include "../cli/editor/marks.h"
#include "../cli/editor/view_edits.h"
#include "../cli/editor/view_tidy.h"
#include "../cli/machine/settings_sync.h"
#include "../cli/machine/trust.h"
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
#include "diffview.h"
#include "explorer.h"
#include "git.h"
#include "gutter.h"
#include "mergeview.h"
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

// tabvla's repository, which a press on the name opens. Then the keys in tabvla's folder for the settings, the
// session's wordmark and the side_menu's group. Then the seconds two starts of one session's boot times can read
// apart. Last, the max bytes of a log in
#define GUI_WINDOW_REPOSITORY "https://github.com/dstroy0/tabvla"
#define GUI_WINDOW_AUTHORS_KEY "git-authors"
#define GUI_WINDOW_WORDMARK_KEY "wordmark.session"
#define GUI_WINDOW_GROUP_KEY "panes.group"
// the View menu's switches as settings: the sticky rows, the eased scroll, the whitespace marks, the formatter's line
// width and the claim. Then the Go menu's switch of Go to File's match, and the Selection menu's Column Selection Mode
#define GUI_WINDOW_STICKY_KEY "sticky"
#define GUI_WINDOW_FUZZY_KEY "fuzzy-files"
#define GUI_WINDOW_COLUMN_KEY "column-mode"
#define GUI_WINDOW_SMOOTH_KEY "smooth-scroll"
#define GUI_WINDOW_WHITESPACE_KEY "render-whitespace"
#define GUI_WINDOW_MARGIN_KEY "margin"
#define GUI_WINDOW_PANES_AUTO_KEY "panes.auto"
// the View menu's switches of the keys that follow the pointer and of the wheel's flick, as settings
#define GUI_WINDOW_FOCUS_FOLLOWS_KEY "focus-follows"
#define GUI_WINDOW_FLICK_KEY "flick-scroll"
// the View menu's switch of the cursor past its line's end, as a setting
#define GUI_WINDOW_PAST_ENDS_KEY "past-ends"
// the View menu's switch of the lines of a comment alone, as a setting
#define GUI_WINDOW_HIDE_COMMENTS_KEY "hide-comments"
// the View menu's switch of the rows that a line wider than the editor takes, as a setting
#define GUI_WINDOW_WORD_WRAP_KEY "word-wrap"
// the View menu's switch of the colors of bracket pairs by their depth, as a setting
#define GUI_WINDOW_PAIRS_KEY "bracket-pairs"
// the View menu's switch of the bar's tools, as a setting
#define GUI_WINDOW_TOOLBAR_KEY "toolbar"
// the View menu's switch of the side_menu kept away until its edge, as a setting
#define GUI_WINDOW_STRIP_EDGE_KEY "strip-edge"
// the View menu's switch of the system's title bar, as a setting
#define GUI_WINDOW_SYSTEM_TITLE_KEY "system-title"
// the View menu's switch of the tabs down the side, as a setting
#define GUI_WINDOW_SIDE_TABS_KEY "side-tabs"
// the settings of the hints in the text: the types that a server infers, and the names of the parameters
#define GUI_WINDOW_TYPE_HINTS_KEY "type-hints"
#define GUI_WINDOW_PARAMETER_HINTS_KEY "parameter-hints"
// the Edit menu's setting of the documentation margin
#define GUI_WINDOW_DOC_MARGIN_KEY "doc-margin"
#define GUI_WINDOW_SESSION_SECONDS 60ULL
#define GUI_WINDOW_LOGON_MAX_LEN 128u
#define GUI_WINDOW_MESSAGE_MAX 8192u

// The text `name` copied into `value_out`, sized for PATH_MAX_LEN, and split there into words at each `byte`. The
// words go into `words_out`, GUI_WINDOW_WORDS of them at max, each ended in place. A run of the byte parts no empty
// words. How many words there are, 0 where the text does not fit the copy
#define GUI_WINDOW_WORDS 8u

typedef struct
{
    WindowWindow *window;
    const WindowWindow *window_read;
    int on;
    int x;
    int y;
    const char *key;
    const char *value;
    unsigned int percent;
    const WindowPreferenceChange *change;
    Rect caret;
    Rect other;
    GuiWindowHit *hit;
    const char *name;
    const char *const *words;
    unsigned int count;
    unsigned int at;
    const Position *place;
    unsigned long long *row_out;
    const CliQuickChoice *choice;
    const GuiPaneOpen *open;
    const StateEntries *entries;
    unsigned int *percent_out;
    int edited;
    // 1 where the keys of the command's item brought it. A command that no branch takes then goes back to the keys'
    // own path, and the call passes nothing on
    int keyed;
    const ViewInput *view_input;
    int starting;
    unsigned int event;
    const CommandLineItem *item;
    const GuiPaneTable *table_read;
    char *value_out;
    unsigned int section;
    unsigned int step;
    unsigned long long row;
    long long pixels;
    double down;
    double across;
    int *line_out;
    float *cell_out;
    unsigned long long *total_out;
    unsigned long long *displayed_out;
    unsigned long long *first_out;
    double *position;
    double to;
    double share;
    const Input *input;
    unsigned int hand;
    int make;
    Rect *rect_out;
    const char **words_out;
    char byte;
    Background *ground;
    unsigned int *pane_number_out;
    const PointerDrive *pointed;
    const TopMenuTool *top_tools;
    unsigned long long time_ms;
} GuiWindowCtx;

#endif

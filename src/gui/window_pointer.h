// tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
// SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
// window_pointer.h: the calls of window.c that keep no state. Each call reads its values from its arguments
// alone. The state machine is in window.c.
#ifndef GUI_WINDOW_POINTER_H
#define GUI_WINDOW_POINTER_H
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
#include "window_menus.h"
#include "window_texts.h"

// The mouse's own motion while the window reads raw input, added up for the door's read. The window's parts take no
// relative motion, and a game's surface reads it
void window_relative(const InputHandlerCfg *args);

// The compass of the autoscroll for the pointer at x, y. It is at rest inside the rest pixels each way. Else it is the
// compass with the arrow lit the way the pointer lies from the press point.
//
// A way is one of eight. A distance across less than 0.414 of the distance down is north or south. That figure is the
// tangent of an eighth of a half turn. The same test the other way gives east or west, and any other way is a diagonal
unsigned int window_autoscroll_compass(const GuiWindowCtx *args);

int window_terminal_grip(const GuiWindowCtx *args);

int window_preview_grip(const GuiWindowCtx *args);

int window_pointer_surface_called(const GuiWindowPointerCfg *args);

int window_shift(const GuiWindowCtx *args);

void window_preferences_hits_called(const GuiWindowHitsCfg *args);

unsigned int window_preferences_hit_called(const GuiWindowInputCfg *args);

void window_hits_called(const GuiWindowHitsCfg *args);

unsigned int window_hit_called(const GuiWindowInputCfg *args);

#endif

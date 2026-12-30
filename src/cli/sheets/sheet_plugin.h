// tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
// SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
// sheet_plugin.h: the form of New Language Plugin. Its fields give the answers that make a plugin. The preview
// has a sample in the language, and the plugin.json that Create writes. Both are texts of the document store, in the
// colors of their grammars (sheet_plugin.c)
#ifndef CLI_SHEET_PLUGIN_H
#define CLI_SHEET_PLUGIN_H
#include "../plugins/plugins_calls.h"
#include "sheet.h"

// the fields of the form, in their order
#define CLI_SHEET_PLUGIN_NAME 0u
#define CLI_SHEET_PLUGIN_ID 1u
#define CLI_SHEET_PLUGIN_EXTENSIONS 2u
#define CLI_SHEET_PLUGIN_FROM 3u
#define CLI_SHEET_PLUGIN_LINE 4u
#define CLI_SHEET_PLUGIN_OPENS 5u
#define CLI_SHEET_PLUGIN_CLOSES 6u
#define CLI_SHEET_PLUGIN_KEYWORDS 7u
#define CLI_SHEET_PLUGIN_TYPES 8u
#define CLI_SHEET_PLUGIN_CONSTANTS 9u
#define CLI_SHEET_PLUGIN_QUOTES 10u
#define CLI_SHEET_PLUGIN_FIELDS 11u

// The plugin that the fields of `sheet` give, drafted. The call stores the sample and the plugin.json in the colors of
// their grammars, with their lines in `sheet`. 1, or 0 with why given, and the last preview stays
int cli_sheet_plugin_read(CliSheet *sheet, VerbaLinea *err_msg);
// the plugin that the fields of `sheet` give, written with its sample to a folder of the reader's plugins. 1 with the
// folder into `folder`, sized for PATH_MAX_LEN, or 0 with why given
int cli_sheet_plugin_created(const CliSheet *sheet, char *folder, VerbaLinea *err_msg);
// The id of the language plugin after `id` in the order of their ids, or before it where `way` is below 0, into `next`,
// sized for NAME_MAX_LEN. It is empty past the last and before the first
void cli_sheet_plugin_next(const char *id, int way, char *next);
// each color of the palette of the last preview passed to `each` with `context`, as plugins_palette_each passes the
// colors of a plugin
void cli_sheet_plugin_colors(PluginColorEach each, void *context);
// the two texts of the preview let go
void cli_sheet_plugin_ended(void);

#endif

// tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
// SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
// plugins_preview.h: the grammar of a plugin that no folder has yet, stored for the colorer. The form of a new plugin
// colors its sample with it (plugins_grammar.c)
#ifndef CLI_PLUGINS_PREVIEW_H
#define CLI_PLUGINS_PREVIEW_H
#include "embed_dispatch_layout.h"
#include "text/json_tree/json_tree.h"

// `plugin` is the node of the plugin in `json`, and `id` is its id for the text of `err_msg`. `key` is the name that
// the colorer keeps its grammar under
typedef struct
{
    const Json *json;
    unsigned int plugin;
    const char *id;
    const char *key;
    VerbaLinea *err_msg;
} PluginsPreviewCfg;

// The grammar of the plugin made whole with the tables of the tree, and stored under `key` in the place of the last one
// there. 1, or 0 with why given
int plugins_preview_store(const PluginsPreviewCfg *args);

typedef struct
{
    int (*store)(const PluginsPreviewCfg *args);
} PluginsPreviewNs;
EMBED_TABLE_LAYOUT(PluginsPreviewNs, store);
EMBED_TABLE_STORAGE PluginsPreviewNs plugins_preview EMBED_UNUSED = {
    .store = plugins_preview_store,
};

#endif

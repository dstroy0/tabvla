// tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
// SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
// plugins_off.h: the plugins that the reader turned off. The setting `plugins.off.<id>` of settings.json in tabvla's
// own folder is `true` for each. The table of the plugins leaves them out. Thus no file opens in their language, and
// they check no file. An extension of theirs goes to the next plugin that names it (plugins_off.c)
#ifndef PLUGINS_OFF_H
#define PLUGINS_OFF_H
#include "embed_dispatch_layout.h"
#include "program/machine/state.h"

typedef struct PluginsOffCfg PluginsOffCfg;

// The settings of tabvla's own folder, for the calls of plugins_off_is. The caller gives them back after the last call.
StateEntries plugins_off_alloc(void);
void plugins_off_release(StateEntries *entries);
// 1 where the reader turned the plugin `id` off, as `entries` has it
int plugins_off_is(const PluginsOffCfg *args);
// The plugin `id` turned off where `off` is 1, else on. The call then reads the plugins again. 1, or 0 where no plugin
// has the id
int plugins_off_set(const PluginsOffCfg *args);

struct PluginsOffCfg
{
    const StateEntries *entries;
    const char *id;
    int off;
};

typedef struct
{
    int (*is)(const PluginsOffCfg *args);
    int (*set)(const PluginsOffCfg *args);
} PluginsOffNs;
EMBED_TABLE_LAYOUT(PluginsOffNs, is, set);
EMBED_TABLE_STORAGE PluginsOffNs plugins_off_table EMBED_UNUSED = {
    .is = plugins_off_is,
    .set = plugins_off_set,
};

#endif

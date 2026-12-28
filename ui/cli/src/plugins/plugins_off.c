// tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
// SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
// plugins_off.c: the plugins that the reader turned off, read from the settings and saved there
#include "plugins_off.h"

#include "base/system_calls/system_calls.h"
#include "program/command_line/saved_setting.h"
#include "program/plugins/plugins.h"

// the start of the key of the setting, before the id of the plugin
#define PLUGINS_OFF_KEY "plugins.off."

// the key of the setting of the plugin `id` into `key`, sized for NAME_MAX_LEN: 1, or 0 where it does not fit
static int off_key(const char *id, char key[NAME_MAX_LEN])
{
    VerbaLinea line = {key, NAME_MAX_LEN, 0ULL};
    mmgr_line_put(&line, PLUGINS_OFF_KEY);
    mmgr_line_put(&line, id);
    return mmgr_line_finish(&line) != 0ULL;
}

StateEntries plugins_off_alloc(void)
{
    char folder[PATH_MAX_LEN];
    if (!EMBED_CALL(folder_internal.home_folder, FolderCtx, .folder_out = folder))
    {
        return (StateEntries){EMBED_NULL, g_plugins_owner, 0u};
    }
    return state_entries_alloc(&(StateEntriesCfg){.folder = folder, .owner = g_plugins_owner});
}

void plugins_off_release(StateEntries *entries)
{
    if (entries->cell != EMBED_NULL)
    {
        state_entries_release(&(StateEntriesCfg){.entries = entries});
    }
}

int plugins_off_is(const PluginsOffCfg *args)
{
    char key[NAME_MAX_LEN];
    char text[16];
    if ((args->entries->cell == EMBED_NULL) || !off_key(args->id, key))
    {
        return 0;
    }
    const char *const value = state_entry_value(
        &(StateEntryCfg){.entries = args->entries, .key = key, .out = text, .capacity = EMBED_SIZEOF(text)});
    return (value != EMBED_NULL) &&
           cellul.eq(&(CatenaFinitaCfg){.src = value, .other = "true", .cap = EMBED_SIZEOF(text)});
}

// The plugin looked for among the files, and whether it is there
typedef struct
{
    const char *id;
    int found;
} PluginsOffFound;

static void off_found(const EachPluginCfg *args)
{
    PluginsOffFound *const found = args->context;
    found->found =
        found->found || cellul.eq(&(CatenaFinitaCfg){.src = args->plugin->id, .other = found->id, .cap = NAME_MAX_LEN});
}

int plugins_off_set(const PluginsOffCfg *args)
{
    PluginsOffFound found = {args->id, 0};
    plugins_files_each(&(PluginsEachCfg){.each = off_found, .context = &found});
    char key[NAME_MAX_LEN];
    if (!found.found || !off_key(args->id, key))
    {
        return 0;
    }
    EMBED_CALL(saved_setting.save, SavedSettingCfg, .key = key, .value = args->off ? "true" : EMBED_NULL);
    // no view shows this setting
    saved_setting_passed();
    plugins_settings_changed();
    plugins_languages_changed();
    return 1;
}

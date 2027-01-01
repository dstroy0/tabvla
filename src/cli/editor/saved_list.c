// tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
// SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
// saved_list.c: a list of one tree written to tabvla's folder as a JSON array of texts, and read back from the saved
// entries
#include "saved_list.h"

#include "base/pool/pool.h"

// the key of a list: its name, then the tree's path
typedef struct
{
    char text[PATH_MAX_LEN + SAVED_LIST_NAME_MAX];
} SavedListKey;

// the key of the list into `key`: 1, or 0 where the list has no tree or its key passes the room
static int saved_list_key(const SavedListCfg *args, SavedListKey *key)
{
    VerbaLinea line = {key->text, EMBED_SIZEOF(key->text), 0ULL};
    mmgr_line_put(&line, args->name);
    mmgr_line_put(&line, args->root);
    return (args->root[0] != '\0') && (mmgr_line_finish(&line) != 0ULL);
}

void saved_list_write(const SavedListCfg *args)
{
    char folder[PATH_MAX_LEN];
    SavedListKey key;
    if (!saved_list_key(args, &key) || !EMBED_CALL(folder_internal.home_folder, FolderCtx, .folder_out = folder))
    {
        return;
    }
    // the array's two brackets and its terminator beside its texts
    const unsigned long long bytes = args->bytes + 3ULL;
    char *const text = g_platform_guard->temporary_buf_alloc(bytes, g_editor_owner);
    if (text == EMBED_NULL)
    {
        return;
    }
    VerbaLinea json = {text, bytes, 0ULL};
    mmgr_line_ch(&json, '[');
    args->put(&json);
    mmgr_line_ch(&json, ']');
    char why[ERR_MSG_MAX_LEN];
    VerbaLinea err_msg = {why, EMBED_SIZEOF(why), 0ULL};
    // a list that passes its bytes saves nothing, as a cut one reads back as none
    if ((mmgr_line_finish(&json) != 0ULL) &&
        !state_value_save(&(StateValueCfg){.folder = folder, .key = key.text, .value = text, .err_msg = &err_msg}) &&
        (args->err_msg != EMBED_NULL) && (mmgr_line_finish(&err_msg) != 0ULL))
    {
        mmgr_line_put(args->err_msg, why);
    }
    g_platform_guard->buf_release(text, g_editor_owner);
}

void saved_list_read(const SavedListCfg *args)
{
    SavedListKey key;
    if ((args->entries == EMBED_NULL) || !saved_list_key(args, &key))
    {
        return;
    }
    const unsigned long long size = state_entry_size(&(StateEntryCfg){.entries = args->entries, .key = key.text});
    char *const text = (size != 0ULL) ? g_platform_guard->temporary_buf_alloc(size + 1ULL, g_editor_owner) : EMBED_NULL;
    if (text == EMBED_NULL)
    {
        return;
    }
    const char *const saved = state_entry_value(
        &(StateEntryCfg){.entries = args->entries, .key = key.text, .out = text, .capacity = size + 1ULL});
    if (saved != EMBED_NULL)
    {
        args->read(saved, cellul.len(&(CatenaFinitaCfg){.src = saved, .cap = size + 1ULL}));
    }
    g_platform_guard->buf_release(text, g_editor_owner);
}

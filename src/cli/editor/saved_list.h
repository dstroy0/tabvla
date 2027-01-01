// tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
// SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
// saved_list.h: a list of one tree, which tabvla's folder keeps as a JSON array of texts. The key of the list is its
// name with the tree's path after it. The marks and the bookmarks keep their lists with it (saved_list.c)
#ifndef CLI_SAVED_LIST_H
#define CLI_SAVED_LIST_H
#include "base/system_calls/command_line_base.h"
#include "program/machine/state.h"

typedef struct SavedListCfg SavedListCfg;

// the most bytes of a list's name, with its terminator
#define SAVED_LIST_NAME_MAX 16u

// The list `name` of the tree at `root` saved. `put` writes each text of the list with a comma between two of them, and
// `bytes` is the most that they take. The JSON is in a cell of the temporary tier for this call alone. A list with no
// tree saves nothing. Where the save fails, `err_msg` takes why, or the call passes over it where that is EMBED_NULL
void saved_list_write(const SavedListCfg *args);
// The list `name` of the tree at `root` read back from the saved `entries`. `read` takes the JSON, its `size` bytes in a
// cell of the temporary tier for this call alone. Where the entries have no such list, the call does not call `read`
void saved_list_read(const SavedListCfg *args);

struct SavedListCfg
{
    const char *name;
    const char *root;
    unsigned long long bytes;
    void (*put)(VerbaLinea *json);
    VerbaLinea *err_msg;
    const StateEntries *entries;
    void (*read)(const char *text, unsigned long long size);
};

#endif

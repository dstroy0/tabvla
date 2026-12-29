// tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
// SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
// settings_home.h: tabvla's own folder made from the folder of its second name, at the first start (settings_home.c).
//
// The folder of the second name is orior (program_names_own.h). At a start with no folder of its own, tabvla copies
// that folder into one. The copy leaves out the files of open windows and the files of r2d. The folder orior stays as
// it is.
#ifndef SETTINGS_HOME_H
#define SETTINGS_HOME_H
#include "base/system_calls/command_line_base.h"
#include "embed_dispatch_layout.h"

typedef struct SettingsHomeCfg SettingsHomeCfg;

// The folder made where it is not there, before any other call reads a setting. The call needs no pool. The folder's
// path goes into `folder_out`, sized for PATH_MAX_LEN, and is empty where the system names none.
//
// 1, or 0 where the copy did not end whole. Then no part of the copy stays, and this process works in the folder
// orior. The next start copies again
int settings_home_init(const SettingsHomeCfg *args);

struct SettingsHomeCfg
{
    char *folder_out;
};

typedef struct
{
    int (*init)(const SettingsHomeCfg *args);
} SettingsHomeNs;
EMBED_TABLE_LAYOUT(SettingsHomeNs, init);
EMBED_TABLE_STORAGE SettingsHomeNs settings_home EMBED_UNUSED = {
    .init = settings_home_init,
};

#endif

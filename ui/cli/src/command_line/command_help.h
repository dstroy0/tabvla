// tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
// SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
// command_help.h: the help for the words that the reader gives. With no words it is one row for each menu, and the
// general forms of a command. With a menu it is the commands of that menu. With a command it is the words that the
// command takes, its keys, and what it does. No call here runs a command (command_line_help.c)
#ifndef COMMAND_HELP_H
#define COMMAND_HELP_H
#include "embed_dispatch_layout.h"
#include "verba_scribo/verba_linea.h"

typedef struct CommandHelpCfg CommandHelpCfg;

// what command_help made of its words: they name nothing and `err_msg` has why, or `out` has the help, or they name a
// job, which the caller shows
#define COMMAND_HELP_REFUSED 0
#define COMMAND_HELP_WRITTEN 1
#define COMMAND_HELP_JOB 2

// the help of `words`, `count` of them, written to `out`: one of the values above. The words are a menu and the chain
// of one of its commands, or one of the command line's own words. `--all` alone is every command of every menu.
int command_help(const CommandHelpCfg *args);
// 1 where the menu of the help has the command `word`, thus `imp help <word>` runs it, else 0
int command_help_own(const CommandHelpCfg *args);

struct CommandHelpCfg
{
    VerbaLinea *out;
    VerbaLinea *err_msg;
    const char *const *words;
    unsigned int count;
    const char *word;
};

typedef struct
{
    int (*write)(const CommandHelpCfg *args);
    int (*own)(const CommandHelpCfg *args);
} CommandHelpNs;
EMBED_TABLE_LAYOUT(CommandHelpNs, write, own);
EMBED_TABLE_STORAGE CommandHelpNs command_help_table EMBED_UNUSED = {
    .write = command_help,
    .own = command_help_own,
};

#endif

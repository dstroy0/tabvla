// tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
// SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
// command_line_entry.h: the command line: the window's menus as words. `<menu> <command>` is the command of that
// menu, `<menu> <job>` the job of a menu of jobs, and the help is the menus listed.
//
// A command that the terminal can do runs here. That is the start of a job, the list and show commands, the bridge, the
// keys and the version. Every other command acts in the window, and the words come to the window to open with the
// command to run in it. Every job that the window lists is a job here, read from the tree the same way. A run goes
// through the same runner with the same checks. The steps share the terminal, its output streams as it comes, and the
// program exits with the job's code (command_line*.c)
#ifndef COMMAND_LINE_ENTRY_H
#define COMMAND_LINE_ENTRY_H
#include "embed_dispatch_layout.h"
#include "program/command_line/command_line.h"

// the words given on the command line, `count` of them, run, into `outcome`. A command runs here, with the code to exit
// with, or the window opens for one that acts there
void command_line_run(const CommandLineInputCfg *args);
// the words that name a launch's command, as the command line takes them, written into `out`
void command_line_launch_words(const CommandLineLaunchOutCfg *args);
// the word `at` of a launch's command
const char *command_line_launch_arg(const CommandLineCfg *args);
// the tree that a command works on, into `root`, sized for PATH_MAX_LEN: 1, or 0 with why given. That is the folder
// that `named` names, else the one above which the code finds the tree's marker. It becomes the tree whose tools come
// first
int command_line_tree(const CommandLineNamedCfg *args);

// the window's command line and its tree (command_line_window.c)
typedef struct
{
    int *window;
} CommandLineWindowCfg;
// the command line run on the words that the program started with, as the system gives them: the code to exit with. The
// field `window` is 1 where the words open the window in its place
int command_line_window(const CommandLineWindowCfg *args);
// the tree that the window opens on, found and readied. Where the window is in a Flatpak's sandbox, the program runs on
// the machine, and every process that it starts stays under it. The code opens the interface for the command line, and
// calls `woken` from the interface's thread as a command comes. It watches the tree, and notes each batch of files
// changed outside the window among its runs. It walks each batch into the tree's branches and passes it to the servers,
// on the watch's own thread
void command_line_tree_begin(void (*woken)(void));
// the catalog's cell taken as the process starts, after the code makes the pool. Thus the cell is at the pool's lowest
// address
void command_line_catalog_alloc(void);
// every server, session and process of the window's ended as the window ends
void command_line_tree_end(void);
// the open tree, EMBED_NULL for none
const char *command_line_root(void);
// 1 where the window's tree is a far host's, in the remote mode that ORIOR_REMOTE begins, else 0
int command_line_remote(void);
// the tree's name, the last part of its folder, empty for none
const char *command_line_tree_name(void);
// the words that the program started with
const Outcome *command_line_launched(void);

typedef struct
{
    void (*run)(const CommandLineInputCfg *args);
} CommandLineInputNs;
EMBED_TABLE_LAYOUT(CommandLineInputNs, run);
EMBED_TABLE_STORAGE CommandLineInputNs command_line_input EMBED_UNUSED = {
    .run = command_line_run,
};

typedef struct
{
    void (*launch_words)(const CommandLineLaunchOutCfg *args);
} CommandLineLaunchOutNs;
EMBED_TABLE_LAYOUT(CommandLineLaunchOutNs, launch_words);
EMBED_TABLE_STORAGE CommandLineLaunchOutNs command_line_launch_out EMBED_UNUSED = {
    .launch_words = command_line_launch_words,
};

typedef struct
{
    const char *(*launch_arg)(const CommandLineCfg *args);
} CommandLineNs;
EMBED_TABLE_LAYOUT(CommandLineNs, launch_arg);
EMBED_TABLE_STORAGE CommandLineNs command_line_table EMBED_UNUSED = {
    .launch_arg = command_line_launch_arg,
};

typedef struct
{
    int (*tree)(const CommandLineNamedCfg *args);
} CommandLineNamedNs;
EMBED_TABLE_LAYOUT(CommandLineNamedNs, tree);
EMBED_TABLE_STORAGE CommandLineNamedNs command_line_named EMBED_UNUSED = {
    .tree = command_line_tree,
};

#endif

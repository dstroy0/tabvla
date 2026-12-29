// tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
// SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
// symbols_long.h: the walk of a file past CLI_SYMBOLS_LARGEST. Its branch gets a mark, and a worker walks each marked
// branch a part at a time. Neither the walk of the tree nor the watch waits for it.
//
// The branch of an open text follows its edits. The worker walks the lines of an edit alone, and a save walks none
#ifndef CODE_SYMBOLS_LONG_H
#define CODE_SYMBOLS_LONG_H
#include "symbols_tree.h"

// The branch at `path` marked for a walk of its file at the stamp `written`, in the generation `generation` of the
// tree. A branch that a caller marked at that stamp before stays as it is
void cli_long_marked(const char *path, unsigned long long written, unsigned long long generation);

// The news of an open text told to the worker: an edit, a save or a close. The call waits for no walk
void cli_long_told(void);

// the stamp of the file at the whole path `full`, as the tree stamps its branch, or 0 where no file is there
unsigned long long cli_long_stamp(const char *full);

// whether the worker still walks a long file, or one awaits it
int cli_long_going(void);
// the bytes of text that the worker colored since the process began. A check of a walk counts its work with them
unsigned long long cli_long_bytes(void);

// The steps of the tree that the worker takes (symbols.c). The caller of the first three runs in a job of the tree.
//
// Whether the tree is still the one of `generation`, with no request to stop
int cli_tree_goes_on(unsigned long long generation);
// The file at `path` left with no names for the reason `why`, or with its names again. The caller runs in no job of the
// tree
void cli_tree_unread(const char *path, SymbolsUnread why, unsigned long long generation);
// The next branch with a mark, its place, or BRANCHES_MAX for none. The generation of the tree goes into
// `generation_out`
unsigned int cli_tree_awaiting(unsigned long long *generation_out);
// the declarations of `walk` put as the branch at `path`, stamped `written`. 1, or 0 where the cells cannot meet it
int cli_tree_walk_joined(const char *path, unsigned long long written, const void *walk);
// the whole path of the tree's file at `path` into `full`, sized for PATH_MAX_LEN
void cli_tree_full(const char *path, char *full);

#endif

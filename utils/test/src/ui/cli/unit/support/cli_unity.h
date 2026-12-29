// tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
// SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
// cli_unity.h: what impero's Unity suites share over the support of export (suite.h): the frames of the views, the
// completions and the servers (cli_unity.c)
#ifndef CLI_UNITY_H
#define CLI_UNITY_H

#include "base/system_calls/command_line_base.h"
#include "includes/develop/editor/view.h"
#include "text/json_tree/json_tree.h"
#include "ui/cli/src/builds/builds.h"
#include "utils/test/support/suite.h"

// each research paper of the tree given to `heard`, by its folder. A paper is a folder with a main.tex, at max three
// folders deep under theory/. The suite runs in build/cli_unit, two folders under the tree's top
void cli_unity_papers(void (*heard)(void *context, const char *folder), void *context);
// git run in `root` with `count` words, at max 6, the test failed unless it exits with 0
void cli_unity_git(const char *root, const char *const *words, unsigned int count);
// The frame of the view under `key`, built and read into the suite's own buffer, EMBED_NULL for none. The next read
// replaces it
const ViewFrame *cli_unity_frame(const char *key);
// whether the completions contain the label `label`
int cli_unity_completes(const Completions *items, const char *label);
// what completes the build file at `path` of the tree at `root` at the end of its text `text`
const Completions *cli_unity_build_completed(const char *root, const char *path, const char *text);
// the address of the server `name`: 127.0.0.1 and `port`, or the variable TABVLA_<name>_ADDRESS read as host:port where
// it has a value; `host` NAME_MAX_LEN bytes
void cli_unity_server(const char *name, unsigned int port, char *host, unsigned int *at);
#endif

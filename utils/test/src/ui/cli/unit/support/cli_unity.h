// tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
// SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
// cli_unity.h: what impero's Unity suites share over the support of export (suite.h): JSON parsed for a test to read,
// the frames of the views, the completions and the servers (cli_unity.c)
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
// `size` bytes of JSON parsed into a tree the suite shares, in place of the last one. Returns the tree, its root in
// `*root`, JSON_NONE where the text is not JSON
const Json *cli_unity_parsed(const char *text, unsigned long long size, unsigned int *root);
// that tree's memory released, for a test that needs no cell allocated
void cli_unity_parsed_released(void);
// The frame of the view under `key`, built and read into the suite's own buffer, EMBED_NULL for none. The next read
// replaces it
const ViewFrame *cli_unity_frame(const char *key);
// a string member of a node of that tree, the empty string where it has none
const char *cli_unity_member_text(unsigned int node, const char *name);
// The first item of the findings array `found` of that tree with the code `code` and a message that contains `part`,
// either EMBED_NULL for any. Returns its node, JSON_NONE where none has them
unsigned int cli_unity_finding(unsigned int found, const char *code, const char *part);
// whether the completions contain the label `label`
int cli_unity_completes(const Completions *items, const char *label);
// what completes the build file at `path` of the tree at `root` at the end of its text `text`
const Completions *cli_unity_build_completed(const char *root, const char *path, const char *text);
// the address of the server `name`: 127.0.0.1 and `port`, or the variable TABVLA_<name>_ADDRESS read as host:port where
// it has a value; `host` NAME_MAX_LEN bytes
void cli_unity_server(const char *name, unsigned int port, char *host, unsigned int *at);
#endif

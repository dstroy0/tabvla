// tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
// SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
// pages_starts.h: the indexes of long files that wait for the open of their file. The walk of the tree makes one as it
// reads a file, and a text that closes leaves its own. The open then reads no line of the file for its index
#ifndef EDITOR_PAGES_STARTS_H
#define EDITOR_PAGES_STARTS_H
#include "text/file_paging/file_paging.h"

// The callers of both run in a job of the pages (cli_pages.c).
//
// A copy of `starts` put as the index of the file at the whole path `full` with the stamp `stamp`. It takes the place
// of an older one of that file, or of the oldest one of all. Where the pool has no room, the open reads the file
void cli_pages_starts_put(const char *full, unsigned long long stamp, const FilePageStarts *starts);
// The index of the file at `full` with the stamp `stamp`, into `starts`, which the caller frees. `starts` stays empty
// where none waits
void cli_pages_starts_get(const char *full, unsigned long long stamp, FilePageStarts *starts);

#endif

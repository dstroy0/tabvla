// tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
// SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
// pages_hits.h: the lines of a block of a long text that can hold a match. A search makes the units of these lines
// alone, and the other lines of the block stay as the file has them
#ifndef EDITOR_PAGES_HITS_H
#define EDITOR_PAGES_HITS_H
#include "text/document/document.h"
#include "text/file_paging/file_paging.h"

// the answer where each line of the block can hold a match, or where the bytes cannot tell
#define PAGES_HITS_ALL 0xffffffffffffffffULL

// The lines of `lines` that can hold a match of `needle`, each once and in order, into `line`, which has a place for
// each line of the block. The answer is their count, or PAGES_HITS_ALL with no line written
unsigned long long pages_hits_find(const FilePageLines *lines, const DocNeedle *needle, unsigned long long *line);

#endif

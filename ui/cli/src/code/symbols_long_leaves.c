// tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
// SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
// symbols_long_leaves.c: the calls of symbols_long_leaves.h. The name of a file is the number of its process and a
// count, `<process>-<count>.leaves`
#include "symbols_long_leaves.h"
#include "embed_atomic.h"
#include "platform/platform.h"
#include "text/text.h"

// the files that the process made, for the name of the next one
static embed_atomic_u32 s_long_leaves_made;

// 1 once the process closes
static embed_atomic_u32 s_long_leaves_closes;

// the folder of the files into `folder`, sized for PATH_MAX_LEN: 1, or 0 where the path does not fit
static int long_leaves_folder(char *folder)
{
    char home[PATH_MAX_LEN];
    if (!EMBED_CALL(folder_internal.home_folder, FolderCtx, .folder_out = home))
    {
        return 0;
    }
    VerbaLinea line = {folder, PATH_MAX_LEN, 0ULL};
    mmgr_line_put(&line, home);
    mmgr_line_put(&line, "/leaves");
    return mmgr_line_finish(&line) != 0ULL;
}

// One entry of the folder at `context`, removed where its process does not run any more. As the process closes, its own
// files go too
static void long_leaves_left(void *context, const char *name, int folder)
{
    // Explicit cast reads the context as the path of the folder
    const char *const within = (const char *)context;
    unsigned long long end = 0ULL;
    const unsigned long long process =
        EMBED_CALL(text_at_size.number, TextAtSizeCfg, .text = name, .at = 0ULL,
                   .size = cellul.len(&(CatenaFinitaCfg){.src = name, .cap = PATH_MAX_LEN}), .end = &end);
    const int own = (EMBED_ATOMIC_LOAD(&s_long_leaves_closes) != 0u) && (process == platform_process_id());
    if (folder || (end == 0ULL) || (name[end] != '-') || (process > 0xffffffffULL) ||
        (!own && EMBED_CALL(pid_internal.process_running, PidCtx, .pid = (unsigned int)process)))
    {
        return;
    }
    char path[PATH_MAX_LEN];
    VerbaLinea line = {path, EMBED_SIZEOF(path), 0ULL};
    mmgr_line_put(&line, within);
    mmgr_line_ch(&line, '/');
    mmgr_line_put(&line, name);
    if (mmgr_line_finish(&line) != 0ULL)
    {
        (void)platform_file_removed(path);
    }
}

// the files of the process removed as it closes. A walk that still goes on then finds no file and keeps no leaves
static void long_leaves_closed(void)
{
    char folder[PATH_MAX_LEN];
    EMBED_ATOMIC_STORE(&s_long_leaves_closes, 1u);
    if (long_leaves_folder(folder))
    {
        (void)platform_folder_listed(folder, long_leaves_left, folder);
    }
}

int cli_long_leaves_begun(CliLongLeavesFile *file)
{
    char folder[PATH_MAX_LEN];
    file->used = 0ULL;
    file->begun = 0;
    // the text of a user goes into the file as classes and lengths, and no other user reads those either
    if (!long_leaves_folder(folder) || !platform_folders_made(folder, 0700u))
    {
        return 0;
    }
    const unsigned int made = EMBED_ATOMIC_ADD_32(&s_long_leaves_made, 1u);
    if (made == 0u)
    {
        (void)platform_at_close(long_leaves_closed);
        (void)platform_folder_listed(folder, long_leaves_left, folder);
    }
    VerbaLinea line = {file->path, EMBED_SIZEOF(file->path), 0ULL};
    mmgr_line_put(&line, folder);
    mmgr_line_ch(&line, '/');
    mmgr_line_decimal(&line, platform_process_id(), 1u);
    mmgr_line_ch(&line, '-');
    mmgr_line_decimal(&line, made, 1u);
    mmgr_line_put(&line, ".leaves");
    file->begun = (mmgr_line_finish(&line) != 0ULL) && platform_file_written(file->path, "", 0ULL);
    return file->begun;
}

int cli_long_leaves_put(CliLongLeavesFile *file, const unsigned char *packed, CliLongLeaves *leaves)
{
    if (!file->begun || !platform_file_written_at(file->path, file->used, packed, leaves->bytes))
    {
        leaves->bytes = 0u;
        return 0;
    }
    leaves->at = file->used;
    file->used += leaves->bytes;
    return 1;
}

int cli_long_leaves_read(const char *path, const CliLongLeaves *leaves, unsigned char *packed)
{
    unsigned long long got = 0ULL;
    return platform_file_read_at(path, leaves->at, packed, leaves->bytes, &got) && (got == leaves->bytes);
}

void cli_long_leaves_ended(CliLongLeavesFile *file)
{
    if (file->begun)
    {
        (void)platform_file_removed(file->path);
    }
    file->begun = 0;
    file->used = 0ULL;
}

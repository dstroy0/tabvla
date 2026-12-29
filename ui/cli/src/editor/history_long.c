// tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
// SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
// history_long.c: the records of the saves of a long file, and an older text of it made from them.
//
// A record is its head, its changes, and the bytes that each change took out, one after the other. An older text is a
// list of parts. A part is a run of bytes of the file on the disk, or of a record. The list starts as the whole file.
// Each record then puts its own bytes in the place of what its save put in
#include "history_long.h"
#include "base/callback_cfg/callback_cfg.h"
#include "base/pool/pool.h"
#include "embed_types.h"
#include "platform/platform.h"

// the first number of a record, "TABBACK1" as its bytes
#define BACK_MAGIC 0x314b434142424154ULL

// the bytes that a copy between two files reads at a time
#define BACK_STAGE (1ULL << 20u)

// the head of a record: the marks and the sizes of the file before the save and after it, and the count of the changes
typedef struct
{
    unsigned long long magic;
    unsigned long long mark_before;
    unsigned long long mark_after;
    unsigned long long size_before;
    unsigned long long size_after;
    unsigned long long changes;
} BackHead;

// the place of a part whose bytes are in the file on the disk, and not in a record
#define BACK_FILE 0xffffffffu

// a part of an older text: the place of its record among the stamps, the byte that it starts at there, and its size
typedef struct
{
    unsigned int record;
    unsigned long long at;
    unsigned long long size;
} BackPart;

// the path of the record of the stamp `at` in `folder`, into `path`, sized for PLATFORM_PATH_BYTES: 1, or 0
static int back_path(const char *folder, unsigned long long at, char *path)
{
    VerbaLinea line = {path, PLATFORM_PATH_BYTES, 0ULL};
    mmgr_line_put(&line, folder);
    mmgr_line_ch(&line, '/');
    mmgr_line_decimal(&line, at, 1u);
    mmgr_line_put(&line, ".back");
    return mmgr_line_finish(&line) != 0ULL;
}

// `size` bytes of the file at `path` from its byte `at` read into `out`: 1, or 0 where the file has fewer
static int back_read(const char *path, unsigned long long at, void *out, unsigned long long size)
{
    unsigned long long got = 0ULL;
    return (size == 0ULL) || (platform_file_read_at(path, at, out, size, &got) && (got == size));
}

// the head of the record of the stamp `at` read, with its path into `path`: 1, or 0 where the file is no whole record
static int back_head(const char *folder, unsigned long long at, char *path, BackHead *head)
{
    unsigned long long size = 0ULL;
    return back_path(folder, at, path) && platform_file_size(path, &size) &&
           back_read(path, 0ULL, head, EMBED_SIZEOF(*head)) && (head->magic == BACK_MAGIC) &&
           (head->changes <= ((size - EMBED_SIZEOF(*head)) / EMBED_SIZEOF(FilePageChange)));
}

// `size` bytes of the file at `from` from its byte `at`, put after the file at `to` through `stage`: 1, or 0
static int back_copied(const char *from, unsigned long long at, unsigned long long size, const char *to,
                       unsigned char *stage)
{
    int put = 1;
    for (unsigned long long done = 0ULL; put && (done < size);)
    {
        const unsigned long long part = ((size - done) < BACK_STAGE) ? (size - done) : BACK_STAGE;
        put = back_read(from, at + done, stage, part) && platform_file_appended(to, stage, part);
        done += part;
    }
    return put;
}

// a record with `head` written at the stamp `at`, with the changes and the old bytes of `save`: 1, or 0 and no file
static int back_written(const char *folder, unsigned long long at, const BackHead *head,
                        const FileSavingWrittenCfg *save)
{
    char path[PLATFORM_PATH_BYTES];
    if (!back_path(folder, at, path))
    {
        return 0;
    }
    unsigned char *const stage = g_platform_guard->temporary_buf_alloc(BACK_STAGE, g_editor_owner);
    int put = (stage != EMBED_NULL) && platform_file_written(path, head, EMBED_SIZEOF(*head)) &&
              ((head->changes == 0ULL) ||
               platform_file_appended(path, save->change, head->changes * EMBED_SIZEOF(*save->change)));
    for (unsigned long long each = 0ULL; put && (each < head->changes); each += 1ULL)
    {
        put = back_copied(save->file, save->change[each].before, save->change[each].before_size, path, stage);
    }
    g_platform_guard->buf_release(stage, g_editor_owner);
    if (!put)
    {
        (void)platform_file_removed(path);
    }
    return put;
}

int cli_history_long_save(const CliHistoryLongCfg *args)
{
    const FileSavingWrittenCfg *const save = args->save;
    BackHead head = {BACK_MAGIC, 0ULL, 0ULL, save->before_size, save->after_size, save->changes};
    if (!save->changed || !file_saving_mark(save->file, &head.mark_before) ||
        !file_saving_mark(save->adjacent, &head.mark_after))
    {
        return 0;
    }
    char path[PLATFORM_PATH_BYTES];
    BackHead newest = {0};
    const int follows = (args->count != 0u) && back_head(args->folder, args->stamps[args->count - 1u], path, &newest) &&
                        (newest.mark_after == head.mark_before) && (newest.size_after == head.size_before);
    if (follows && (save->changes == 0ULL))
    {
        // the bytes are the same, and the file has a new mark all the same
        newest.mark_after = head.mark_after;
        return platform_file_written_at(path, 0ULL, &newest, EMBED_SIZEOF(newest));
    }
    unsigned long long at = args->at;
    if (!follows)
    {
        // no older record leads back from this file any more
        for (unsigned int each = 0u; each < args->count; each += 1u)
        {
            if (back_path(args->folder, args->stamps[each], path))
            {
                (void)platform_file_removed(path);
            }
        }
        const BackHead begun = {BACK_MAGIC,       head.mark_before, head.mark_before,
                                head.size_before, head.size_before, 0ULL};
        if (!back_written(args->folder, at, &begun, save))
        {
            return 0;
        }
        at += 1ULL;
    }
    return back_written(args->folder, at, &head, save);
}

unsigned int cli_history_long_oldest(const CliHistoryLongCfg *args)
{
    char path[PLATFORM_PATH_BYTES];
    unsigned long long mark = 0ULL;
    unsigned long long size = 0ULL;
    unsigned int oldest = args->count;
    int fits = file_saving_mark(args->path, &mark) && platform_file_size(args->path, &size);
    while (fits && (oldest != 0u))
    {
        BackHead head = {0};
        fits = back_head(args->folder, args->stamps[oldest - 1u], path, &head) && (head.mark_after == mark) &&
               (head.size_after == size);
        oldest -= fits ? 1u : 0u;
        mark = head.mark_before;
        size = head.size_before;
    }
    return oldest;
}

// the parts of `part` that have the bytes from `*done` to before `to` put after the `*count` ones at `out`. `*at` is
// the part that the walk came to, and `*passed` is the bytes before it
static void parts_put(const BackPart *part, unsigned long long parts, unsigned long long *at,
                      unsigned long long *passed, unsigned long long *done, unsigned long long to, BackPart *out,
                      unsigned long long *count)
{
    while ((*done < to) && (*at < parts))
    {
        const BackPart *const one = &part[*at];
        const unsigned long long end = *passed + one->size;
        const unsigned long long stop = (end < to) ? end : to;
        if (stop > *done)
        {
            out[*count] = (BackPart){one->record, one->at + (*done - *passed), stop - *done};
            *count += 1ULL;
            *done = stop;
        }
        if (end <= to)
        {
            *passed = end;
            *at += 1ULL;
        }
    }
}

// The parts of the text before the save of the record at the place `record`, from those of the text after it. The list
// at `*part` gives way to a new one. 1, or 0 where the record is not whole or the cells refuse the list
static int back_undone(const CliHistoryLongCfg *args, unsigned int record, BackPart **part, unsigned long long *parts)
{
    char path[PLATFORM_PATH_BYTES];
    BackHead head = {0};
    if (!back_head(args->folder, args->stamps[record], path, &head))
    {
        return 0;
    }
    const unsigned long long bytes = head.changes * EMBED_SIZEOF(FilePageChange);
    FilePageChange *const change = g_platform_guard->temporary_buf_alloc(bytes + EMBED_SIZEOF(*change), g_editor_owner);
    // a change cuts one part in two at most, and it gives one of its own
    BackPart *const out = g_platform_guard->temporary_buf_alloc(
        (*parts + (2ULL * head.changes) + 1ULL) * EMBED_SIZEOF(*out), g_editor_owner);
    int made = (change != EMBED_NULL) && (out != EMBED_NULL) && back_read(path, EMBED_SIZEOF(head), change, bytes);
    unsigned long long count = 0ULL;
    unsigned long long at = 0ULL;
    unsigned long long passed = 0ULL;
    unsigned long long done = 0ULL;
    unsigned long long old = EMBED_SIZEOF(head) + bytes;
    for (unsigned long long each = 0ULL; made && (each < head.changes); each += 1ULL)
    {
        // a record that something damaged can have changes in no order
        made = (change[each].after >= done) && (change[each].after <= head.size_after) &&
               (change[each].after_size <= (head.size_after - change[each].after));
        if (made)
        {
            parts_put(*part, *parts, &at, &passed, &done, change[each].after, out, &count);
            if (change[each].before_size != 0ULL)
            {
                out[count] = (BackPart){record, old, change[each].before_size};
                count += 1ULL;
            }
            old += change[each].before_size;
            done = change[each].after + change[each].after_size;
        }
    }
    if (made)
    {
        parts_put(*part, *parts, &at, &passed, &done, head.size_after, out, &count);
        g_platform_guard->buf_release(*part, g_editor_owner);
        *part = out;
        *parts = count;
    }
    else
    {
        g_platform_guard->buf_release(out, g_editor_owner);
    }
    g_platform_guard->buf_release(change, g_editor_owner);
    return made;
}

int cli_history_long_write(const CliHistoryLongCfg *args)
{
    const unsigned int oldest = cli_history_long_oldest(args);
    unsigned int place = oldest;
    while ((place < args->count) && (args->stamps[place] != args->at))
    {
        place += 1u;
    }
    unsigned long long size = 0ULL;
    if ((place >= args->count) || !platform_file_size(args->path, &size))
    {
        return 0;
    }
    unsigned char *const stage = g_platform_guard->temporary_buf_alloc(BACK_STAGE, g_editor_owner);
    BackPart *part = g_platform_guard->temporary_buf_alloc(EMBED_SIZEOF(*part), g_editor_owner);
    unsigned long long parts = 1ULL;
    int made = (stage != EMBED_NULL) && (part != EMBED_NULL);
    if (made)
    {
        part[0] = (BackPart){BACK_FILE, 0ULL, size};
    }
    // the text after the save of `place` equals the text before the save of the next record
    for (unsigned int record = args->count - 1u; made && (record > place); record -= 1u)
    {
        made = back_undone(args, record, &part, &parts);
    }
    made = made && platform_file_written(args->to, "", 0ULL);
    const int begun = made;
    for (unsigned long long each = 0ULL; made && (each < parts); each += 1ULL)
    {
        char path[PLATFORM_PATH_BYTES];
        const int in_file = part[each].record == BACK_FILE;
        made = (in_file || back_path(args->folder, args->stamps[part[each].record], path)) &&
               back_copied(in_file ? args->path : path, part[each].at, part[each].size, args->to, stage);
    }
    if (begun && !made)
    {
        (void)platform_file_removed(args->to);
    }
    g_platform_guard->buf_release(part, g_editor_owner);
    g_platform_guard->buf_release(stage, g_editor_owner);
    return made;
}

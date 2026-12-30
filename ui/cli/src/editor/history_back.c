// tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
// SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
// history_back.c: the records of the saves of a file, and an older text of it made from them.
//
// A record is its head, and then each change with the bytes that it took out. The changes of a paged save come from two
// lists of ranges. Every byte that both the old file and the new one took from the file of the text is in both. What
// lies between two such ranges is a change.
//
// An older text is a list of parts. A part is a run of bytes of the file on the disk, or of a record. The list starts
// as the whole file. Each record then puts its own bytes in the place of what its save put in.
//
// The lists have no bound, and thus they are files. A call has one cell with four windows and a stage
#include "history_back.h"
#include "base/callback_cfg/callback_cfg.h"
#include "base/pool/pool.h"
#include "base/system_calls/command_line_base.h"
#include "embed_types.h"
#include "platform/platform.h"

// the first number of a record, "TABBACK2" as its bytes, and the one of the ranges that a save left, "TABSPAN1"
#define BACK_MAGIC 0x324b434142424154ULL
#define SPAN_MAGIC 0x314e415053424154ULL

// the name of the ranges that the last save left, in the folder of the file
#define BACK_LAST "last.spans"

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

// a change: the bytes `before_size` at `before` of the old file gave way to `after_size` bytes at `after` of the new
// one
typedef struct
{
    unsigned long long before;
    unsigned long long before_size;
    unsigned long long after;
    unsigned long long after_size;
} BackChange;

// the head of a file of ranges, with the mark of the file that their save made
typedef struct
{
    unsigned long long magic;
    unsigned long long mark;
} SpanHead;

// the stamp of a part whose bytes are in the file on the disk, and not in a record
#define BACK_FILE 0ULL

// a part of an older text: the stamp of its record, the byte that it starts at there, and its size
typedef struct
{
    unsigned long long stamp;
    unsigned long long at;
    unsigned long long size;
} BackPart;

// A file read through a window. `at` is the next byte to read, and `end` is the byte that the read stops at
typedef struct
{
    char path[PLATFORM_PATH_BYTES];
    unsigned char *window;
    unsigned long long from;
    unsigned long long size;
    unsigned long long at;
    unsigned long long end;
    int failed;
} BackReader;

// a file written through the stage, `written` bytes so far and `used` that wait
typedef struct
{
    char path[PLATFORM_PATH_BYTES];
    unsigned char *stage;
    unsigned long long used;
    unsigned long long written;
    int failed;
} BackWriter;

// the path `folder`/`name` with `stamp` for a name of EMBED_NULL, and then `ending`, into `path`: 1, or 0
static int back_path(char *path, const char *folder, const char *name, unsigned long long stamp, const char *ending)
{
    VerbaLinea line = {path, PLATFORM_PATH_BYTES, 0ULL};
    mmgr_line_put(&line, folder);
    if (name != EMBED_NULL)
    {
        mmgr_line_put(&line, name);
    }
    else
    {
        mmgr_line_ch(&line, '/');
        mmgr_line_decimal(&line, stamp, 1u);
    }
    mmgr_line_put(&line, ending);
    return mmgr_line_finish(&line) != 0ULL;
}

static int back_renamed(const char *from, const char *to)
{
    return EMBED_CALL(query_from_internal.file_rename, QueryFromCtx, .from = from, .to = to);
}

// ---- the reads and the writes ----

// the reader over the file at `path` from its byte `at` to its end, with the window `window`
static void reader_begun(BackReader *reader, const char *path, unsigned long long at, unsigned char *window)
{
    reader->window = window;
    reader->from = 0ULL;
    reader->size = 0ULL;
    reader->at = at;
    reader->end = 0ULL;
    (void)cellul.copy(&(CatenaFinitaCfg){.dst = reader->path, .src = path, .cap = PLATFORM_PATH_BYTES});
    reader->failed = !platform_file_size(path, &reader->end);
}

// the bytes that the window has at the place of the reader, their count into `count`: 0 at the end or at a refusal
static const unsigned char *reader_window(BackReader *reader, unsigned long long *count)
{
    *count = 0ULL;
    if (reader->failed || (reader->at >= reader->end))
    {
        return reader->window;
    }
    if ((reader->at < reader->from) || (reader->at >= (reader->from + reader->size)))
    {
        const unsigned long long rest = reader->end - reader->at;
        reader->from = reader->at;
        reader->size = 0ULL;
        reader->failed = !platform_file_read_at(reader->path, reader->at, reader->window,
                                                (rest < CLI_BACK_WINDOW) ? rest : CLI_BACK_WINDOW, &reader->size) ||
                         (reader->size == 0ULL);
    }
    *count = reader->failed ? 0ULL : (reader->from + reader->size) - reader->at;
    return reader->window + (reader->at - reader->from);
}

// `size` bytes read into `out`: 1, or 0 where the file has fewer
static int reader_get(BackReader *reader, void *out, unsigned long long size)
{
    unsigned char *const bytes = out;
    for (unsigned long long done = 0ULL; done < size;)
    {
        unsigned long long count = 0ULL;
        const unsigned char *const window = reader_window(reader, &count);
        const unsigned long long part = (count < (size - done)) ? count : (size - done);
        if (part == 0ULL)
        {
            return 0;
        }
        memor.cpy(&(MemoriaCfg){.dst = bytes + done, .src = window, .bytes = (embed_word)part});
        reader->at += part;
        done += part;
    }
    return 1;
}

// the file at `path` made anew for the writer, with the stage `stage`
static void writer_begun(BackWriter *writer, const char *path, unsigned char *stage)
{
    writer->stage = stage;
    writer->used = 0ULL;
    writer->written = 0ULL;
    (void)cellul.copy(&(CatenaFinitaCfg){.dst = writer->path, .src = path, .cap = PLATFORM_PATH_BYTES});
    writer->failed = !platform_file_written(path, "", 0ULL);
}

// the bytes that wait put into the file. Each call of a file ends so: 1, or 0 where the disk refused a write
static int writer_flushed(BackWriter *writer)
{
    writer->failed = writer->failed ||
                     ((writer->used != 0ULL) && !platform_file_appended(writer->path, writer->stage, writer->used));
    writer->written += writer->used;
    writer->used = 0ULL;
    return !writer->failed;
}

static void writer_put(BackWriter *writer, const void *bytes, unsigned long long size)
{
    if ((CLI_BACK_STAGE - writer->used) < size)
    {
        (void)writer_flushed(writer);
    }
    memor.cpy(&(MemoriaCfg){.dst = writer->stage + writer->used, .src = bytes, .bytes = (embed_word)size});
    writer->used += size;
}

// `size` bytes of the file of `reader` from its byte `at` put after the writer's: 1, or 0
static int writer_copied(BackWriter *writer, BackReader *reader, unsigned long long at, unsigned long long size)
{
    reader->at = at;
    for (unsigned long long done = 0ULL; (done < size) && !writer->failed && !reader->failed;)
    {
        const unsigned long long rest = size - done;
        if (rest >= CLI_BACK_WINDOW)
        {
            // a long run goes into the stage itself, and no window holds it first
            if (writer->used == CLI_BACK_STAGE)
            {
                (void)writer_flushed(writer);
            }
            const unsigned long long room = CLI_BACK_STAGE - writer->used;
            const unsigned long long part = (rest < room) ? rest : room;
            unsigned long long got = 0ULL;
            reader->failed =
                !platform_file_read_at(reader->path, reader->at, writer->stage + writer->used, part, &got) ||
                (got != part);
            writer->used += reader->failed ? 0ULL : part;
            reader->at += part;
            done += part;
            continue;
        }
        unsigned long long count = 0ULL;
        const unsigned char *const window = reader_window(reader, &count);
        const unsigned long long part = (count < rest) ? count : rest;
        if (part == 0ULL)
        {
            return 0;
        }
        writer_put(writer, window, part);
        reader->at += part;
        done += part;
    }
    return !writer->failed && !reader->failed;
}

// ---- the ranges of a save ----

int cli_history_spill_begun(CliHistorySpill *spill, const char *path)
{
    const SpanHead head = {0ULL, 0ULL};
    spill->used = 0u;
    spill->failed = 0;
    (void)cellul.copy(&(CatenaFinitaCfg){.dst = spill->path, .src = path, .cap = PLATFORM_PATH_BYTES});
    spill->begun = platform_file_written(path, &head, EMBED_SIZEOF(head));
    return spill->begun;
}

static void spill_flushed(CliHistorySpill *spill)
{
    spill->failed = spill->failed || ((spill->used != 0u) && !platform_file_appended(spill->path, spill->span,
                                                                                     (unsigned long long)spill->used *
                                                                                         EMBED_SIZEOF(spill->span[0])));
    spill->used = 0u;
}

void cli_history_spill_put(CliHistorySpill *spill, const FilePageSpan *span)
{
    if (!spill->begun)
    {
        return;
    }
    if (spill->used == CLI_BACK_SPILL_SPANS)
    {
        spill_flushed(spill);
    }
    spill->span[spill->used] = *span;
    spill->used += 1u;
}

void cli_history_spill_ended(CliHistorySpill *spill)
{
    if (spill->begun)
    {
        (void)platform_file_removed(spill->path);
        spill->begun = 0;
    }
}

// ---- the records ----

// the head of the record of the stamp `stamp` read, with its path into `path`: 1, or 0 where it is no record
static int back_head(const char *folder, unsigned long long stamp, char *path, BackHead *head)
{
    unsigned long long got = 0ULL;
    return back_path(path, folder, EMBED_NULL, stamp, ".back") &&
           platform_file_read_at(path, 0ULL, head, EMBED_SIZEOF(*head), &got) && (got == EMBED_SIZEOF(*head)) &&
           (head->magic == BACK_MAGIC);
}

// A record as its changes come. It is `<stamp>.part` until it is whole, and thus a cut in the middle of a save leaves
// no record that is not
typedef struct
{
    BackHead head;
    BackWriter writer;
    BackReader old;
} RecordGoing;

static void record_begun(RecordGoing *going, const char *part, const char *old, unsigned char *cell)
{
    reader_begun(&going->old, old, 0ULL, cell);
    writer_begun(&going->writer, part, cell + (4ULL * CLI_BACK_WINDOW));
    writer_put(&going->writer, &going->head, EMBED_SIZEOF(going->head));
}

static void record_changed(RecordGoing *going, const BackChange *change)
{
    writer_put(&going->writer, change, EMBED_SIZEOF(*change));
    (void)writer_copied(&going->writer, &going->old, change->before, change->before_size);
    going->head.changes += 1ULL;
}

// The record at its end, which gets the stamp of `args`, or the next one where the history starts with it. 1, or 0 with
// no record of it left
static int record_kept(const CliHistoryBackCfg *args, RecordGoing *going)
{
    char path[PLATFORM_PATH_BYTES];
    BackHead newest = {0};
    const BackHead head = going->head;
    const char *const part = going->writer.path;
    int whole = writer_flushed(&going->writer) && !going->old.failed;
    const int follows = (args->count != 0u) && back_head(args->folder, args->stamps[args->count - 1u], path, &newest) &&
                        (newest.mark_after == head.mark_before) && (newest.size_after == head.size_before);
    if (!whole || (follows && (head.changes == 0ULL)))
    {
        (void)platform_file_removed(part);
        // the bytes are the same, and the file has a new mark all the same
        newest.mark_after = head.mark_after;
        return whole && platform_file_written_at(path, 0ULL, &newest, EMBED_SIZEOF(newest));
    }
    unsigned long long at = args->at;
    if (!follows)
    {
        // no older record leads back from this file any more
        for (unsigned int each = 0u; each < args->count; each += 1u)
        {
            if (back_path(path, args->folder, EMBED_NULL, args->stamps[each], ".back"))
            {
                (void)platform_file_removed(path);
            }
        }
        // a save that changed no byte leaves the file with its new mark, and this record is then the whole history
        const int same = head.changes == 0ULL;
        const BackHead begun = {BACK_MAGIC,       head.mark_before, same ? head.mark_after : head.mark_before,
                                head.size_before, head.size_before, 0ULL};
        whole = back_path(path, args->folder, EMBED_NULL, at, ".back") &&
                platform_file_written(path, &begun, EMBED_SIZEOF(begun));
        if (same)
        {
            (void)platform_file_removed(part);
            return whole;
        }
        at += 1ULL;
    }
    whole = whole && platform_file_written_at(part, 0ULL, &head, EMBED_SIZEOF(head)) &&
            back_path(path, args->folder, EMBED_NULL, at, ".back") && back_renamed(part, path);
    if (!whole)
    {
        (void)platform_file_removed(part);
    }
    return whole;
}

// ---- a paged save ----

// The next range of `reader`: 1, or 0 past the last one
static int span_read(BackReader *reader, FilePageSpan *span)
{
    return (reader->at < reader->end) && reader_get(reader, span, EMBED_SIZEOF(*span));
}

// The next range of `reader`, or of the one range `whole` where `reader` is EMBED_NULL: 1, or 0 past the last one
static int span_next(BackReader *reader, FilePageSpan *whole, FilePageSpan *span)
{
    if (reader != EMBED_NULL)
    {
        return span_read(reader, span);
    }
    *span = *whole;
    whole->size = 0ULL;
    return span->size != 0ULL;
}

// The changes between two files that took the ranges of `before` and of `after` from one file, put into the record. The
// ranges of each list go up in all their places
static void changes_put(RecordGoing *going, BackReader *before, FilePageSpan *whole, BackReader *after)
{
    FilePageSpan left = {0};
    FilePageSpan right = {0};
    int lefts = span_next(before, whole, &left);
    int rights = span_read(after, &right);
    unsigned long long old_done = 0ULL;
    unsigned long long new_done = 0ULL;
    for (int goes_on = 1; goes_on && !going->writer.failed && !going->old.failed;)
    {
        goes_on = lefts && rights;
        // past the last shared range, the ends of the two files close the last change
        unsigned long long old_at = going->head.size_before;
        unsigned long long new_at = going->head.size_after;
        unsigned long long size = 0ULL;
        if (goes_on)
        {
            const unsigned long long left_end = left.from + left.size;
            const unsigned long long right_end = right.from + right.size;
            const unsigned long long from = (left.from > right.from) ? left.from : right.from;
            const unsigned long long to = (left_end < right_end) ? left_end : right_end;
            const int shared = from < to;
            if (shared)
            {
                size = to - from;
                old_at = left.to + (from - left.from);
                new_at = right.to + (from - right.from);
            }
            lefts = (left_end <= right_end) ? span_next(before, whole, &left) : lefts;
            rights = (right_end <= left_end) ? span_read(after, &right) : rights;
            if (!shared)
            {
                continue;
            }
        }
        if ((old_at != old_done) || (new_at != new_done))
        {
            record_changed(going, &(BackChange){old_done, old_at - old_done, new_done, new_at - new_done});
        }
        old_done = old_at + size;
        new_done = new_at + size;
    }
}

int cli_history_back_paged(const CliHistoryBackCfg *args)
{
    const FileSavingWrittenCfg *const save = args->save;
    CliHistorySpill *const spill = args->spill;
    RecordGoing going = {.head = {BACK_MAGIC, 0ULL, 0ULL, save->before_size, save->after_size, 0ULL}};
    char part[PLATFORM_PATH_BYTES];
    char last[PLATFORM_PATH_BYTES];
    SpanHead head = {0};
    unsigned long long got = 0ULL;
    spill_flushed(spill);
    if (!save->spanned || !spill->begun || spill->failed || !file_saving_mark(save->file, &going.head.mark_before) ||
        !file_saving_mark(save->adjacent, &going.head.mark_after) ||
        !back_path(part, args->folder, EMBED_NULL, args->at, ".part") ||
        !back_path(last, args->folder, "/" BACK_LAST, 0ULL, ""))
    {
        return 0;
    }
    // the ranges of the save before must be those of the file that is there now
    const int known = !save->saved || (platform_file_read_at(last, 0ULL, &head, EMBED_SIZEOF(head), &got) &&
                                       (got == EMBED_SIZEOF(head)) && (head.magic == SPAN_MAGIC) &&
                                       (head.mark == going.head.mark_before));
    unsigned char *const cell =
        known ? g_platform_guard->temporary_buf_alloc(CLI_BACK_CELL, g_editor_owner) : EMBED_NULL;
    int kept = 0;
    if (cell != EMBED_NULL)
    {
        BackReader before;
        BackReader after;
        FilePageSpan whole = {0ULL, 0ULL, save->before_size};
        record_begun(&going, part, save->file, cell);
        reader_begun(&after, spill->path, EMBED_SIZEOF(head), cell + CLI_BACK_WINDOW);
        if (save->saved)
        {
            reader_begun(&before, last, EMBED_SIZEOF(head), cell + (2ULL * CLI_BACK_WINDOW));
        }
        changes_put(&going, save->saved ? &before : EMBED_NULL, &whole, &after);
        going.old.failed = going.old.failed || after.failed || (save->saved && before.failed);
        kept = record_kept(args, &going);
        g_platform_guard->buf_release(cell, g_editor_owner);
    }
    // the ranges of this save stay for the next one, whose text can go on from the same file
    head = (SpanHead){SPAN_MAGIC, going.head.mark_after};
    if (platform_file_written_at(spill->path, 0ULL, &head, EMBED_SIZEOF(head)) && back_renamed(spill->path, last))
    {
        spill->begun = 0;
    }
    return kept;
}

// ---- a short save ----

// The bytes that the two files share from their starts, `most` at most
static unsigned long long shared_start(BackReader *one, BackReader *other, unsigned long long most)
{
    unsigned long long same = 0ULL;
    while (same < most)
    {
        unsigned long long counts[2] = {0ULL, 0ULL};
        const unsigned char *const left = reader_window(one, &counts[0]);
        const unsigned char *const right = reader_window(other, &counts[1]);
        const unsigned long long count = (counts[0] < counts[1]) ? counts[0] : counts[1];
        const unsigned long long stop = (count < (most - same)) ? count : (most - same);
        unsigned long long at = 0ULL;
        while ((at < stop) && (left[at] == right[at]))
        {
            at += 1ULL;
        }
        same += at;
        one->at += at;
        other->at += at;
        if ((stop == 0ULL) || (at < stop))
        {
            break;
        }
    }
    return same;
}

// the bytes that the two files share at their ends, `most` at most, read a window at a time from the ends back
static unsigned long long shared_end(BackReader *one, BackReader *other, unsigned long long most)
{
    unsigned long long same = 0ULL;
    while (same < most)
    {
        const unsigned long long rest = most - same;
        const unsigned long long part = (rest < CLI_BACK_WINDOW) ? rest : CLI_BACK_WINDOW;
        unsigned long long counts[2] = {0ULL, 0ULL};
        one->at = one->end - same - part;
        other->at = other->end - same - part;
        one->size = 0ULL;
        other->size = 0ULL;
        const unsigned char *const left = reader_window(one, &counts[0]);
        const unsigned char *const right = reader_window(other, &counts[1]);
        if ((counts[0] < part) || (counts[1] < part))
        {
            one->failed = 1;
            break;
        }
        unsigned long long at = 0ULL;
        while ((at < part) && (left[part - 1ULL - at] == right[part - 1ULL - at]))
        {
            at += 1ULL;
        }
        same += at;
        if (at < part)
        {
            break;
        }
    }
    return same;
}

int cli_history_back_short(const CliHistoryBackCfg *args)
{
    RecordGoing going = {.head = {BACK_MAGIC, args->mark, 0ULL, 0ULL, 0ULL, 0ULL}};
    char part[PLATFORM_PATH_BYTES];
    if (!file_saving_mark(args->path, &going.head.mark_after) ||
        !platform_file_size(args->was, &going.head.size_before) ||
        !platform_file_size(args->path, &going.head.size_after) ||
        !back_path(part, args->folder, EMBED_NULL, args->at, ".part"))
    {
        return 0;
    }
    unsigned char *const cell = g_platform_guard->temporary_buf_alloc(CLI_BACK_CELL, g_editor_owner);
    if (cell == EMBED_NULL)
    {
        return 0;
    }
    BackReader before;
    BackReader after;
    record_begun(&going, part, args->was, cell);
    reader_begun(&before, args->was, 0ULL, cell + CLI_BACK_WINDOW);
    reader_begun(&after, args->path, 0ULL, cell + (2ULL * CLI_BACK_WINDOW));
    const unsigned long long sizes[2] = {going.head.size_before, going.head.size_after};
    const unsigned long long least = (sizes[0] < sizes[1]) ? sizes[0] : sizes[1];
    const unsigned long long start = shared_start(&before, &after, least);
    const unsigned long long end = shared_end(&before, &after, least - start);
    if ((start + end) < ((sizes[0] > sizes[1]) ? sizes[0] : sizes[1]))
    {
        record_changed(&going, &(BackChange){start, sizes[0] - start - end, start, sizes[1] - start - end});
    }
    going.old.failed = going.old.failed || before.failed || after.failed;
    const int kept = record_kept(args, &going);
    g_platform_guard->buf_release(cell, g_editor_owner);
    return kept;
}

// ---- the way back ----

unsigned int cli_history_back_oldest(const CliHistoryBackCfg *args)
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

int cli_history_back_size(const CliHistoryBackCfg *args)
{
    char path[PLATFORM_PATH_BYTES];
    BackHead head = {0};
    const int found = back_head(args->folder, args->at, path, &head);
    *args->size_out = found ? head.size_after : 0ULL;
    return found;
}

// The walk over the parts of a text, with the reader of their list and the part that it came to. The rest of the part
// starts at the byte `at` of the text
typedef struct
{
    BackReader list;
    BackPart part;
    unsigned long long at;
} PartsWalk;

// the bytes of the walk to before the byte `to` of the text gone past, and put into `out` where it is there: 1, or 0
static int parts_to(PartsWalk *walk, unsigned long long to, BackWriter *out)
{
    while (walk->at < to)
    {
        if ((walk->part.size == 0ULL) && !reader_get(&walk->list, &walk->part, EMBED_SIZEOF(walk->part)))
        {
            return 0;
        }
        const unsigned long long rest = to - walk->at;
        const unsigned long long take = (walk->part.size < rest) ? walk->part.size : rest;
        if ((out != EMBED_NULL) && (take != 0ULL))
        {
            writer_put(out, &(BackPart){walk->part.stamp, walk->part.at, take}, EMBED_SIZEOF(BackPart));
        }
        walk->part.at += take;
        walk->part.size -= take;
        walk->at += take;
    }
    return 1;
}

// The list of the parts at `list` with the save of the record of `stamp` undone, into the file at `out`. 1, or 0 where
// the record is not whole or the disk refuses a write
static int back_undone(const char *folder, unsigned long long stamp, const char *list, const char *out,
                       unsigned char *cell)
{
    char path[PLATFORM_PATH_BYTES];
    BackHead head = {0};
    if (!back_head(folder, stamp, path, &head))
    {
        return 0;
    }
    PartsWalk walk = {.at = 0ULL};
    BackReader record;
    BackWriter writer;
    reader_begun(&walk.list, list, 0ULL, cell);
    reader_begun(&record, path, EMBED_SIZEOF(head), cell + CLI_BACK_WINDOW);
    writer_begun(&writer, out, cell + (4ULL * CLI_BACK_WINDOW));
    int made = 1;
    for (unsigned long long each = 0ULL; made && !writer.failed && (each < head.changes); each += 1ULL)
    {
        BackChange change = {0};
        // a record that something damaged can have changes in no order, or fewer bytes than it says
        made = reader_get(&record, &change, EMBED_SIZEOF(change)) && (change.after >= walk.at) &&
               (change.after <= head.size_after) && (change.after_size <= (head.size_after - change.after)) &&
               (change.before_size <= (record.end - record.at)) && parts_to(&walk, change.after, &writer) &&
               parts_to(&walk, change.after + change.after_size, EMBED_NULL);
        if (made && (change.before_size != 0ULL))
        {
            writer_put(&writer, &(BackPart){stamp, record.at, change.before_size}, EMBED_SIZEOF(BackPart));
        }
        record.at += change.before_size;
    }
    made = made && parts_to(&walk, head.size_after, &writer);
    return writer_flushed(&writer) && made;
}

// the bytes of the parts at `list` put into the file at `args->to`: 1, or 0
static int parts_written(const CliHistoryBackCfg *args, const char *list, unsigned char *cell)
{
    BackReader parts;
    BackReader file;
    BackReader record;
    BackWriter writer;
    BackPart part = {0};
    unsigned long long stamp = BACK_FILE;
    char path[PLATFORM_PATH_BYTES];
    reader_begun(&parts, list, 0ULL, cell);
    reader_begun(&file, args->path, 0ULL, cell + CLI_BACK_WINDOW);
    writer_begun(&writer, args->to, cell + (4ULL * CLI_BACK_WINDOW));
    int made = !file.failed && !parts.failed;
    while (made && (parts.at < parts.end))
    {
        made = reader_get(&parts, &part, EMBED_SIZEOF(part));
        if (made && (part.stamp != BACK_FILE) && (part.stamp != stamp))
        {
            stamp = part.stamp;
            made = back_path(path, args->folder, EMBED_NULL, stamp, ".back");
            if (made)
            {
                reader_begun(&record, path, 0ULL, cell + (2ULL * CLI_BACK_WINDOW));
            }
        }
        made = made && writer_copied(&writer, (part.stamp == BACK_FILE) ? &file : &record, part.at, part.size);
    }
    return writer_flushed(&writer) && made;
}

int cli_history_back_write(const CliHistoryBackCfg *args)
{
    unsigned int place = cli_history_back_oldest(args);
    while ((place < args->count) && (args->stamps[place] != args->at))
    {
        place += 1u;
    }
    char lists[2][PLATFORM_PATH_BYTES];
    BackPart whole = {BACK_FILE, 0ULL, 0ULL};
    if ((place >= args->count) || !platform_file_size(args->path, &whole.size) ||
        !back_path(lists[0], args->to, "", 0ULL, ".parts") || !back_path(lists[1], args->to, "", 0ULL, ".other"))
    {
        return 0;
    }
    unsigned char *const cell = g_platform_guard->temporary_buf_alloc(CLI_BACK_CELL, g_editor_owner);
    int made = (cell != EMBED_NULL) && platform_file_written(lists[0], &whole, EMBED_SIZEOF(whole));
    unsigned int from = 0u;
    // the text after the save of `place` equals the text before the save of the next record
    for (unsigned int record = args->count - 1u; made && (record > place); record -= 1u)
    {
        made = back_undone(args->folder, args->stamps[record], lists[from], lists[1u - from], cell);
        from = 1u - from;
    }
    if (made && !parts_written(args, lists[from], cell))
    {
        (void)platform_file_removed(args->to);
        made = 0;
    }
    (void)platform_file_removed(lists[0]);
    (void)platform_file_removed(lists[1]);
    g_platform_guard->buf_release(cell, g_editor_owner);
    return made;
}

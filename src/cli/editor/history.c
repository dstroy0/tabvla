// tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
// SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
// history.c: the saves of a file stored, listed and read back
#include "history.h"
#include "ascii_persona_bitorum/ascii_persona_bitorum.h"
#include "base/callback_cfg/callback_cfg.h"
#include "base/pool/pool.h"
#include "embed_types.h"
#include "text/messages/messages.h"
#include "text/regexp/regexp.h"
#include "text/text.h"

// the max saves that a file retains
#define CLI_HISTORY_RETAIN_MAX 100u

// The stamps of a folder of snapshots as one call reads them, in a movable cell of the call that grows as it finds
// them. Also how many there are, and the cell's capacity. `ending` is of the names that count, and EMBED_NULL is for
// the snapshots
typedef struct
{
    const CarcerMovableEntry *cell;
    unsigned int count;
    unsigned int capacity;
    const char *ending;
} HistoryStamps;

typedef struct
{
    const char *text;
    VerbaLinea *line;
    const char *home;
    const char *root;
    const char *path;
    char *folder_out;
    const char *folder;
    unsigned long long at;
    char *path_out;
    const char *ending;
    HistoryStamps *stamps;
    unsigned long long stamp;
} HistoryCtx;

// `stamp` added at the end of `stamps`, the cell grown to twice its capacity where it is full: 1, or 0 where the
// cells refuse the growth
static int history_stamp_add(const HistoryCtx *args)
{
    if (args->stamps->count == args->stamps->capacity)
    {
        const unsigned int capacity = (args->stamps->capacity != 0u) ? args->stamps->capacity * 2u : 16u;
        const CarcerMovableEntry *const grown = g_platform_guard->movable_buf_alloc(
            (unsigned long long)capacity * EMBED_SIZEOF(args->stamp), g_editor_owner);
        if (grown == EMBED_NULL)
        {
            return 0;
        }
        for (unsigned int at = 0u; at < args->stamps->count; at += 1u)
        {
            unsigned long long held = 0ULL;
            (void)g_platform_guard->movable_buf_read(&(CarcerMovableCfg){.cell = args->stamps->cell,
                                                                         .offset = (embed_word)at * EMBED_SIZEOF(held),
                                                                         .dst = &held,
                                                                         .bytes = EMBED_SIZEOF(held)});
            (void)g_platform_guard->movable_buf_write(&(CarcerMovableCfg){.cell = grown,
                                                                          .offset = (embed_word)at * EMBED_SIZEOF(held),
                                                                          .src = &held,
                                                                          .bytes = EMBED_SIZEOF(held)});
        }
        if (args->stamps->cell != EMBED_NULL)
        {
            (void)g_platform_guard->movable_buf_release(args->stamps->cell, g_editor_owner);
        }
        args->stamps->cell = grown;
        args->stamps->capacity = capacity;
    }
    (void)g_platform_guard->movable_buf_write(
        &(CarcerMovableCfg){.cell = args->stamps->cell,
                            .offset = (embed_word)args->stamps->count * EMBED_SIZEOF(args->stamp),
                            .src = &args->stamp,
                            .bytes = EMBED_SIZEOF(args->stamp)});
    args->stamps->count += 1u;
    return 1;
}

// the stamps' cell given back and the list emptied
static void history_stamps_release(const HistoryCtx *args)
{
    if (args->stamps->cell != EMBED_NULL)
    {
        (void)g_platform_guard->movable_buf_release(args->stamps->cell, g_editor_owner);
    }
    *args->stamps = (HistoryStamps){0};
}
// FNV-1a over the bytes, which names a folder the same on every run, sixteen hex digits
EMBED_INLINE void cli_hash_append(const HistoryCtx *args)
{
    unsigned long long value = 0xcbf29ce484222325ULL;
    for (const char *at = args->text; at[0] != '\0'; at += 1)
    {
        value = (value ^ (unsigned char)at[0]) * 0x100000001b3ULL;
    }
    mmgr_line_hex(args->line, value, 16u);
}

// the folder of a file's snapshots under tabvla's folder `home` into `folder`, sized for PATH_MAX_LEN: 1, or 0
// where it does not fit
EMBED_INLINE int executables_folder_get(const HistoryCtx *args)
{
    // the tree's top names the folder of a file's history, and a window with no tree passes none
    if (args->root == EMBED_NULL)
    {
        args->folder_out[0] = '\0';
        return 0;
    }
    const char *const slash =
        EMBED_CALL(text_byte.last, TextByteCfg, .text = args->path,
                   .length_value = cellul.len(&(CatenaFinitaCfg){.src = args->path, .cap = POOL_BYTES}), .byte = '/');
    const char *const name = (slash != EMBED_NULL) ? (slash + 1) : args->path;
    unsigned int characters[PATH_MAX_LEN];
    const unsigned long long count = EMBED_CALL(regexp_text.characters, RegexpTextCfg, .text = name,
                                                .size = cellul.len(&(CatenaFinitaCfg){.src = name, .cap = POOL_BYTES}),
                                                .characters = characters, .capacity_u64 = PATH_MAX_LEN);
    VerbaLinea line = {args->folder_out, PATH_MAX_LEN, 0ULL};
    mmgr_line_put(&line, args->home);
    mmgr_line_put(&line, "/history/");
    EMBED_CALL(cli_hash_append, HistoryCtx, .line = &line, .text = args->root);
    mmgr_line_ch(&line, '/');
    EMBED_CALL(cli_hash_append, HistoryCtx, .line = &line, .text = args->path);
    mmgr_line_ch(&line, '-');
    for (unsigned long long at = 0ULL; at < count; at += 1ULL)
    {
        const unsigned int character = characters[at];
        if (EMBED_CALL(regexp_character.property, RegexpLetterCfg, .property = REGEXP_CHARACTER,
                       .character = character) ||
            EMBED_CALL(regexp_character.property, RegexpLetterCfg, .property = REGEXP_NUMBER, .character = character) ||
            (character == '.') || (character == '_') || (character == '-'))
        {
            EMBED_CALL(line_character_internal.utf8_append, LineLetterCtx, .line = &line, .character = character);
        }
    }
    const int fits = mmgr_line_ok(&line);
    mmgr_line_finish(&line);
    return fits;
}

// the path of the snapshot at `at` in `folder` into `path`, sized for PATH_MAX_LEN
EMBED_INLINE int cli_snapshot_path(const HistoryCtx *args)
{
    VerbaLinea line = {args->path_out, PATH_MAX_LEN, 0ULL};
    mmgr_line_put(&line, args->folder);
    mmgr_line_ch(&line, '/');
    mmgr_line_decimal(&line, args->at, 1u);
    mmgr_line_put(&line, args->ending);
    const int fits = mmgr_line_ok(&line);
    mmgr_line_finish(&line);
    return fits;
}

// one file of the folder read where it names a snapshot, `<number>.txt`: its stamp added to the stamps
static void cli_stamp_each(const EachNameIsFolderCfg *args)
{
    HistoryStamps *const stamps = (HistoryStamps *)args->context;
    const unsigned long long length = cellul.len(&(CatenaFinitaCfg){.src = args->name, .cap = POOL_BYTES});
    const char *const ending = (stamps->ending != EMBED_NULL) ? stamps->ending : ".txt";
    const unsigned long long ends = cellul.len(&(CatenaFinitaCfg){.src = ending, .cap = 8u});
    if (args->is_folder || (length <= ends) ||
        (!cellul.eq(&(CatenaFinitaCfg){.src = args->name + length - ends, .other = ending, .cap = POOL_BYTES})))
    {
        return;
    }
    unsigned long long value = 0ULL;
    for (unsigned long long at = 0ULL; at < (length - ends); at += 1ULL)
    {
        const char digit = args->name[at];
        // Explicit cast reads the byte as its code point
        if (!(ascii.in(&(AsciiCfg){.type = MMGR_ASCII_NUM, .byte = (embed_u8)digit})) ||
            (value > ((0xffffffffffffffffULL - (unsigned long long)(digit - '0')) / 10ULL)))
        {
            return;
        }
        value = (value * 10ULL) + (unsigned long long)(digit - '0');
    }
    (void)EMBED_CALL(history_stamp_add, HistoryCtx, .stamps = stamps, .stamp = value);
}

// the stamps of a folder read into `stamps` in order, the oldest first: their count
EMBED_INLINE unsigned int cli_stamps(const HistoryCtx *args)
{
    HistoryStamps *const stamps = args->stamps;
    EMBED_CALL(query_folder_each_internal.folder_each, QueryFolderEachCtx, .folder = args->folder,
               .each = cli_stamp_each, .context_bytess = stamps);
    for (unsigned int at = 1u; at < stamps->count; at += 1u)
    {
        unsigned long long stamp = 0ULL;
        (void)g_platform_guard->movable_buf_read(&(CarcerMovableCfg){.cell = stamps->cell,
                                                                     .offset = (embed_word)at * EMBED_SIZEOF(stamp),
                                                                     .dst = &stamp,
                                                                     .bytes = EMBED_SIZEOF(stamp)});
        unsigned int place = at;
        // the stamp before the place, moved up while it orders after the stamp
        unsigned long long before = 0ULL;
        (void)g_platform_guard->movable_buf_read(
            &(CarcerMovableCfg){.cell = stamps->cell,
                                .offset = (embed_word)((place > 0u) ? place - 1u : 0u) * EMBED_SIZEOF(before),
                                .dst = &before,
                                .bytes = EMBED_SIZEOF(before)});
        while ((place > 0u) && (before > stamp))
        {
            (void)g_platform_guard->movable_buf_write(
                &(CarcerMovableCfg){.cell = stamps->cell,
                                    .offset = (embed_word)place * EMBED_SIZEOF(before),
                                    .src = &before,
                                    .bytes = EMBED_SIZEOF(before)});
            place -= 1u;
            (void)g_platform_guard->movable_buf_read(
                &(CarcerMovableCfg){.cell = stamps->cell,
                                    .offset = (embed_word)((place > 0u) ? place - 1u : 0u) * EMBED_SIZEOF(before),
                                    .dst = &before,
                                    .bytes = EMBED_SIZEOF(before)});
        }
        (void)g_platform_guard->movable_buf_write(&(CarcerMovableCfg){.cell = stamps->cell,
                                                                      .offset = (embed_word)place * EMBED_SIZEOF(stamp),
                                                                      .src = &stamp,
                                                                      .bytes = EMBED_SIZEOF(stamp)});
    }
    return stamps->count;
}

// The records of a file: their folder, the whole path of the file, and their stamps in a cell, the oldest first
typedef struct
{
    char folder[PATH_MAX_LEN];
    char full[PATH_MAX_LEN];
    unsigned long long *stamps;
    unsigned int count;
} FileRecords;

// The records of the file at `path` under the tree at `root` read into `records`. The caller gives the cell back in
// each case. 1, or 0 where a path does not fit or the cells refuse the list
static int file_records_read(const char *root, const char *path, FileRecords *records)
{
    char home[PATH_MAX_LEN];
    records->stamps = EMBED_NULL;
    records->count = 0u;
    if (!EMBED_CALL(folder_internal.home_folder, FolderCtx, .folder_out = home) ||
        !EMBED_CALL(executables_folder_get, HistoryCtx, .home = home, .root = root, .path = path,
                    .folder_out = records->folder))
    {
        return 0;
    }
    VerbaLinea full = {records->full, EMBED_SIZEOF(records->full), 0ULL};
    mmgr_line_put(&full, root);
    mmgr_line_ch(&full, '/');
    mmgr_line_put(&full, path);
    if (mmgr_line_finish(&full) == 0ULL)
    {
        return 0;
    }
    HistoryStamps stamps = {.ending = ".back"};
    const unsigned int count = EMBED_CALL(cli_stamps, HistoryCtx, .folder = records->folder, .stamps = &stamps);
    const embed_word bytes = (embed_word)count * EMBED_SIZEOF(*records->stamps);
    records->stamps = (count != 0u) ? g_platform_guard->temporary_buf_alloc(bytes, g_editor_owner) : EMBED_NULL;
    if (records->stamps != EMBED_NULL)
    {
        (void)g_platform_guard->movable_buf_read(
            &(CarcerMovableCfg){.cell = stamps.cell, .dst = records->stamps, .bytes = bytes});
        records->count = count;
    }
    EMBED_CALL(history_stamps_release, HistoryCtx, .stamps = &stamps);
    return records->count == count;
}

unsigned int cli_history_stamps(const CliHistoryStampsCfg *args)
{
    char home[PATH_MAX_LEN];
    char folder[PATH_MAX_LEN];
    if (!EMBED_CALL(folder_internal.home_folder, FolderCtx, .folder_out = home) ||
        !EMBED_CALL(executables_folder_get, HistoryCtx, .home = home, .root = args->root, .path = args->path,
                    .folder_out = folder))
    {
        return 0u;
    }
    HistoryStamps stamps = {0};
    const unsigned int count = EMBED_CALL(cli_stamps, HistoryCtx, .folder = folder, .stamps = &stamps);
    unsigned int copied = (count < args->capacity) ? count : args->capacity;
    if (copied != 0u)
    {
        (void)g_platform_guard->movable_buf_read(
            &(CarcerMovableCfg){.cell = stamps.cell,
                                .dst = args->stamps_out,
                                .bytes = (embed_word)copied * EMBED_SIZEOF(unsigned long long)});
    }
    EMBED_CALL(history_stamps_release, HistoryCtx, .stamps = &stamps);
    // the whole texts of an earlier tabvla are the older ones
    FileRecords records;
    if (file_records_read(args->root, args->path, &records))
    {
        const unsigned int oldest = EMBED_CALL(cli_history_back_oldest, CliHistoryBackCfg, .folder = records.folder,
                                               .stamps = records.stamps, .count = records.count, .path = records.full);
        for (unsigned int at = oldest; (at < records.count) && (copied < args->capacity); at += 1u)
        {
            args->stamps_out[copied] = records.stamps[at];
            copied += 1u;
        }
    }
    g_platform_guard->buf_release(records.stamps, g_editor_owner);
    return copied;
}

// the path of the file `name` of the call in `folder` into `path`, sized for PATH_MAX_LEN: 1, or 0
static int history_beside(char *path, const char *folder, const char *name)
{
    VerbaLinea line = {path, PATH_MAX_LEN, 0ULL};
    mmgr_line_put(&line, folder);
    mmgr_line_put(&line, name);
    return mmgr_line_finish(&line) != 0ULL;
}

// The saves of `folder` past the kept count gone, the oldest first. A whole text of an earlier tabvla is older than
// each record
static void history_pruned(const char *folder)
{
    static const char *const s_endings[2] = {".txt", ".back"};
    HistoryStamps stamps[2] = {{.ending = ".txt"}, {.ending = ".back"}};
    unsigned int count = 0u;
    for (unsigned int kind = 0u; kind < 2u; kind += 1u)
    {
        count += EMBED_CALL(cli_stamps, HistoryCtx, .folder = folder, .stamps = &stamps[kind]);
    }
    for (unsigned int kind = 0u; kind < 2u; kind += 1u)
    {
        for (unsigned int at = 0u; (at < stamps[kind].count) && (count > CLI_HISTORY_RETAIN_MAX); at += 1u)
        {
            unsigned long long oldest = 0ULL;
            char path[PATH_MAX_LEN];
            (void)g_platform_guard->movable_buf_read(
                &(CarcerMovableCfg){.cell = stamps[kind].cell,
                                    .offset = (embed_word)at * EMBED_SIZEOF(oldest),
                                    .dst = &oldest,
                                    .bytes = EMBED_SIZEOF(oldest)});
            if (EMBED_CALL(cli_snapshot_path, HistoryCtx, .folder = folder, .at = oldest, .path_out = path,
                           .ending = s_endings[kind]))
            {
                (void)platform_file_removed(path);
            }
            count -= 1u;
        }
        EMBED_CALL(history_stamps_release, HistoryCtx, .stamps = &stamps[kind]);
    }
}

// The folder of the saves of the file made where it is not there, and its records read. The caller gives the cell back
// in each case. 1, or 0
static int history_begun(const CliHistoryFileCfg *args, FileRecords *records)
{
    return file_records_read(args->root, args->path, records) &&
           EMBED_CALL(query_folder_context_internal.folder_init, QueryFolderContextCtx, .folder = records->folder);
}

// the stamp of the next save, after each one that is there
static unsigned long long history_next(const FileRecords *records)
{
    const unsigned long long now = wall_milliseconds();
    const unsigned long long after = (records->count != 0u) ? records->stamps[records->count - 1u] + 1ULL : 0ULL;
    return (now > after) ? now : after;
}

void cli_history_taken(const CliHistoryFileCfg *args)
{
    CliHistorySpill *const spill = args->spill;
    if (!spill->begun && !spill->failed)
    {
        FileRecords records;
        char path[PATH_MAX_LEN];
        spill->failed = !history_begun(args, &records) || !history_beside(path, records.folder, "/next.spans") ||
                        !cli_history_spill_begun(spill, path);
        g_platform_guard->buf_release(records.stamps, g_editor_owner);
    }
    cli_history_spill_put(spill, args->span);
}

int cli_history_paged_kept(const CliHistoryFileCfg *args)
{
    FileRecords records;
    int kept = 0;
    if (history_begun(args, &records))
    {
        const unsigned long long at = history_next(&records);
        kept = EMBED_CALL(cli_history_back_paged, CliHistoryBackCfg, .folder = records.folder, .stamps = records.stamps,
                          .count = records.count, .save = args->save, .spill = args->spill, .at = at);
        unsigned long long mark = 0ULL;
        // A save with no ranges, as one of two kinds of line ends, has its change from a read of the two files
        kept = kept || (file_saving_mark(args->save->file, &mark) &&
                        EMBED_CALL(cli_history_back_short, CliHistoryBackCfg, .folder = records.folder,
                                   .stamps = records.stamps, .count = records.count, .was = args->save->file,
                                   .mark = mark, .path = args->save->adjacent, .at = at));
        history_pruned(records.folder);
    }
    cli_history_spill_ended(args->spill);
    g_platform_guard->buf_release(records.stamps, g_editor_owner);
    return kept;
}

int cli_history_before_taken(const CliHistoryFileCfg *args)
{
    CliHistoryBefore *const before = args->before;
    FileRecords records;
    unsigned long long after = 0ULL;
    before->there = history_begun(args, &records) && file_saving_mark(records.full, &before->mark) &&
                    history_beside(before->was, records.folder, "/was.text");
    if (before->there)
    {
        // a file that changes in the time of its copy gives no text to go back to
        const int copied =
            EMBED_CALL(query_from_internal.file_copy, QueryFromCtx, .from = records.full, .to = before->was) &&
            file_saving_mark(records.full, &after) && (after == before->mark);
        if (!copied)
        {
            cli_history_before_gone(before);
        }
    }
    g_platform_guard->buf_release(records.stamps, g_editor_owner);
    return before->there;
}

int cli_history_short_kept(const CliHistoryFileCfg *args)
{
    FileRecords records = {.stamps = EMBED_NULL};
    const int kept = args->before->there && history_begun(args, &records) &&
                     EMBED_CALL(cli_history_back_short, CliHistoryBackCfg, .folder = records.folder,
                                .stamps = records.stamps, .count = records.count, .was = args->before->was,
                                .mark = args->before->mark, .path = records.full, .at = history_next(&records));
    if (kept)
    {
        history_pruned(records.folder);
    }
    g_platform_guard->buf_release(records.stamps, g_editor_owner);
    return kept;
}

void cli_history_before_gone(CliHistoryBefore *before)
{
    if (before->there)
    {
        (void)platform_file_removed(before->was);
        before->there = 0;
    }
}

int cli_history_long(const CliHistoryFileCfg *args)
{
    FileRecords records;
    unsigned long long was = 0ULL;
    unsigned long long now = 0ULL;
    const int found = file_records_read(args->root, args->path, &records) &&
                      EMBED_CALL(cli_history_back_size, CliHistoryBackCfg, .folder = records.folder, .at = args->at,
                                 .size_out = &was) &&
                      platform_file_size(records.full, &now);
    g_platform_guard->buf_release(records.stamps, g_editor_owner);
    return found && ((was >= CLI_HISTORY_LONG) || (now >= CLI_HISTORY_LONG));
}

int cli_history_text(const CliHistoryFileCfg *args)
{
    FileRecords records;
    const int written =
        file_records_read(args->root, args->path, &records) &&
        EMBED_CALL(cli_history_back_write, CliHistoryBackCfg, .folder = records.folder, .stamps = records.stamps,
                   .count = records.count, .path = records.full, .to = args->to, .at = args->at);
    g_platform_guard->buf_release(records.stamps, g_editor_owner);
    return written;
}

// The path of a file with the text of the save of the stamp `args->at` into `path`, where the text is under `capacity`
// bytes. `made` is 1 where the call made that file, and the caller removes it. 1, or 0
static int history_text_file(const CliHistoryCfg *args, const char *folder, unsigned long long capacity, char *path,
                             int *made)
{
    unsigned long long size = 0ULL;
    if (EMBED_CALL(cli_snapshot_path, HistoryCtx, .folder = folder, .at = args->at, .path_out = path,
                   .ending = ".txt") &&
        platform_file_size(path, &size))
    {
        return size < capacity;
    }
    *made = EMBED_CALL(cli_history_back_size, CliHistoryBackCfg, .folder = folder, .at = args->at, .size_out = &size) &&
            (size < capacity) && history_beside(path, folder, "/read.text") &&
            EMBED_CALL(cli_history_text, CliHistoryFileCfg, .root = args->root, .path = args->path, .at = args->at,
                       .to = path);
    return *made;
}

int cli_history_read(const CliHistoryCfg *args)
{
    unsigned long long at = args->at;
    char home[PATH_MAX_LEN];
    char folder[PATH_MAX_LEN];
    char snapshot[PATH_MAX_LEN];
    if (!EMBED_CALL(folder_internal.home_folder, FolderCtx, .folder_out = home))
    {
        mmgr_line_put(args->err_msg, command_line_message("history.no-home-folder"));
        return 0;
    }
    int made = 0;
    const unsigned long long capacity = mmgr_line_ok(args->out) ? (args->out->capacity - args->out->at) : 0ULL;
    const int found = EMBED_CALL(executables_folder_get, HistoryCtx, .home = home, .root = args->root,
                                 .path = args->path, .folder_out = folder) &&
                      history_text_file(args, folder, capacity, snapshot, &made);
    const unsigned long long size =
        found ? platform_file_sized_read(snapshot, (unsigned char *)(args->out->out + args->out->at), capacity)
              : PLATFORM_UNREAD;
    if (made)
    {
        (void)platform_file_removed(snapshot);
    }
    if (size == PLATFORM_UNREAD)
    {
        command_line_message_put(&(MessageCfg){.id = "history.no-snapshot",
                                               .out = args->err_msg,
                                               .names = (const char *const[]){"path"},
                                               .values = (const char *const[]){args->path},
                                               .count = 1u,
                                               .number_names = (const char *const[]){"at"},
                                               .numbers = (const unsigned long long[]){(unsigned long long)(at)},
                                               .number_count = 1u});
        return 0;
    }
    args->out->at += size;
    return 1;
}

// tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
// SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
// settings_home.c: tabvla's own folder made from the folder that it shares, at the first start. The copy goes into a
// folder beside its place, and one rename puts it there. Thus a copy that stops leaves no folder that looks whole, and
// two programs that start together make one folder
#include "settings_home.h"
#include "base/system_calls/query_calls.h"
#include "base/system_calls/system_calls.h"
#include "platform/platform.h"
#include "program/program_names.h"
#include "text/json_tree/json_tree.h"

// the max bytes of the settings file, and of the file with its paths written again
#define SETTINGS_HOME_BYTES (1u << 20u)
#define SETTINGS_HOME_MOVED_BYTES (2u * SETTINGS_HOME_BYTES)

// the folders that the copy leaves out, as they belong to every program that shares the folder, and to r2d
static const char *const s_left_out[] = {"windows", "r2d"};

// The settings as the file has them, and with their paths written again. Both are static, as the copy runs before the
// pool is there
static char s_settings[SETTINGS_HOME_BYTES + 1u];
static char s_moved[SETTINGS_HOME_MOVED_BYTES];

typedef struct
{
    const char *from;
    const char *to;
    const char *into;
    VerbaLinea *line;
} SettingsHomeCtx;

// One listing of a folder in the copy. It holds the folder and its copy, and whether each file went. It also
// holds two names of folders in it. The copy left the first last, and it goes into the second next
typedef struct
{
    const char *from;
    const char *to;
    const char *after;
    char *next;
    int top;
    int whole;
} SettingsHomeListing;

// whether the copy leaves out the entry `name` of the shared folder
EMBED_INLINE int settings_home_left_out(const EachNameIsFolderCfg *args)
{
    unsigned int at = 0u;
    while ((at < EMBED_SIZEOF(s_left_out) / EMBED_SIZEOF(s_left_out[0])) &&
           !cellul.eq(&(CatenaFinitaCfg){.src = args->name, .other = s_left_out[at], .cap = POOL_BYTES}))
    {
        at += 1u;
    }
    return at < EMBED_SIZEOF(s_left_out) / EMBED_SIZEOF(s_left_out[0]);
}

// `from`/`into` into `line`: its length, or 0 where it does not fit
EMBED_INLINE unsigned long long settings_home_joined(const SettingsHomeCtx *args)
{
    mmgr_line_put(args->line, args->from);
    mmgr_line_ch(args->line, '/');
    mmgr_line_put(args->line, args->into);
    return mmgr_line_finish(args->line);
}

// whether the name `from` comes before the name `to` in the order of their bytes. `to` is in a buffer of PATH_MAX_LEN
EMBED_INLINE int settings_home_before(const SettingsHomeCtx *args)
{
    const unsigned long long bound = cellul.len(&(CatenaFinitaCfg){.src = args->from, .cap = PATH_MAX_LEN - 1u}) + 1u;
    const unsigned long long at = cellul.diff(&(CatenaFinitaCfg){.src = args->from, .other = args->to, .cap = bound});
    // Explicit cast: a byte of a name has an order with no sign
    return (at < bound) && ((unsigned char)args->from[at] < (unsigned char)args->to[at]);
}

// One entry of a folder. The first listing of a folder copies each file. Each listing keeps the first folder after the
// one that the copy left last
static void settings_home_entry(const EachNameIsFolderCfg *args)
{
    SettingsHomeListing *const listing = (SettingsHomeListing *)args->context;
    if (!listing->whole || (listing->top && settings_home_left_out(args)))
    {
        return;
    }
    const int first = listing->after[0] == '\0';
    char name[PATH_MAX_LEN];
    VerbaLinea name_line = {name, EMBED_SIZEOF(name), 0ULL};
    mmgr_line_put(&name_line, args->name);
    if (mmgr_line_finish(&name_line) == 0ULL)
    {
        listing->whole = 0;
        return;
    }
    if (args->is_folder)
    {
        if ((first || EMBED_CALL(settings_home_before, SettingsHomeCtx, .from = listing->after, .to = name)) &&
            ((listing->next[0] == '\0') ||
             EMBED_CALL(settings_home_before, SettingsHomeCtx, .from = name, .to = listing->next)))
        {
            memor.cpy(&(MemoriaCfg){.dst = listing->next, .src = name, .bytes = name_line.at + 1u});
        }
        return;
    }
    if (!first)
    {
        return;
    }
    char from[PATH_MAX_LEN];
    char to[PATH_MAX_LEN];
    VerbaLinea from_line = {from, EMBED_SIZEOF(from), 0ULL};
    VerbaLinea to_line = {to, EMBED_SIZEOF(to), 0ULL};
    listing->whole = (EMBED_CALL(settings_home_joined, SettingsHomeCtx, .from = listing->from, .into = name,
                                 .line = &from_line) != 0ULL) &&
                     (EMBED_CALL(settings_home_joined, SettingsHomeCtx, .from = listing->to, .into = name,
                                 .line = &to_line) != 0ULL) &&
                     EMBED_CALL(query_from_internal.file_copy, QueryFromCtx, .from = from, .to = to);
}

// The folder `from` copied with all that it holds into `to`, a new folder. The copy walks the tree with one path, and
// thus it takes the same stack at any depth, as query_remove does. It goes into each folder's folders in the order of
// their names, and goes back up to the parent, which it lists again. A link that leads back to its own folder makes
// the path pass its bound, and the copy stops
static int settings_home_copied(const SettingsHomeCtx *args)
{
    char from[PATH_MAX_LEN];
    char to[PATH_MAX_LEN];
    char after[PATH_MAX_LEN];
    char next[PATH_MAX_LEN];
    VerbaLinea from_line = {from, EMBED_SIZEOF(from), 0ULL};
    VerbaLinea to_line = {to, EMBED_SIZEOF(to), 0ULL};
    mmgr_line_put(&from_line, args->from);
    mmgr_line_put(&to_line, args->to);
    const unsigned long long top = mmgr_line_finish(&from_line);
    unsigned long long from_length = top;
    unsigned long long to_length = mmgr_line_finish(&to_line);
    int whole = (from_length != 0ULL) && (to_length != 0ULL) &&
                EMBED_CALL(query_folder_context_internal.folder_init, QueryFolderContextCtx, .folder = to);
    after[0] = '\0';
    while (whole)
    {
        next[0] = '\0';
        SettingsHomeListing listing = {
            .from = from, .to = to, .after = after, .next = next, .top = from_length == top, .whole = 1};
        whole = EMBED_CALL(query_folder_each_internal.folder_each, QueryFolderEachCtx, .folder = from,
                           .each = settings_home_entry, .context_bytess = &listing) &&
                listing.whole;
        if (whole && (next[0] != '\0'))
        {
            // down into the next folder, whose first listing copies its files
            mmgr_line_ch(&from_line, '/');
            mmgr_line_put(&from_line, next);
            mmgr_line_ch(&to_line, '/');
            mmgr_line_put(&to_line, next);
            from_length = mmgr_line_finish(&from_line);
            to_length = mmgr_line_finish(&to_line);
            after[0] = '\0';
            whole = (from_length != 0ULL) && (to_length != 0ULL) &&
                    EMBED_CALL(query_folder_context_internal.folder_init, QueryFolderContextCtx, .folder = to);
            continue;
        }
        if (!whole || (from_length == top))
        {
            break;
        }
        // Up to the parent. The folder that the copy leaves has its name past the last separator.
        // The path of the copy ends in the same name
        const char *const slash = cellul.chr_last(&(CatenaFinitaCfg){.src = from, .cap = from_length, .byte = '/'});
        const unsigned long long cut = from_length - (unsigned long long)(slash - from);
        memor.cpy(&(MemoriaCfg){.dst = after, .src = slash + 1u, .bytes = cut});
        from_length -= cut;
        to_length -= cut;
        from[from_length] = '\0';
        to[to_length] = '\0';
        from_line = (VerbaLinea){from, EMBED_SIZEOF(from), from_length};
        to_line = (VerbaLinea){to, EMBED_SIZEOF(to), to_length};
    }
    return whole;
}

// the path `from` as a JSON string has it, into `line`, with no quotes
EMBED_INLINE unsigned long long settings_home_escaped(const SettingsHomeCtx *args)
{
    char quoted[2u * PATH_MAX_LEN];
    VerbaLinea quoted_line = {quoted, EMBED_SIZEOF(quoted), 0ULL};
    EMBED_CALL(json_tree_text_length.json_quote, JsonTreeTextLengthCfg, .text = args->from,
               .length = cellul.len(&(CatenaFinitaCfg){.src = args->from, .cap = PATH_MAX_LEN}), .out = &quoted_line);
    const unsigned long long length = mmgr_line_finish(&quoted_line);
    if (length <= 2ULL)
    {
        return 0ULL;
    }
    mmgr_line_put_n(args->line, quoted + 1u, length - 2ULL);
    return mmgr_line_finish(args->line);
}

// Each path of the settings that names the shared folder `from`, or a place in it, written with the folder `to`. The
// settings are the copy's, in the folder `into`. 1, or 0 where the file does not fit
// or its write fails
static int settings_home_paths(const SettingsHomeCtx *args)
{
    char path[PATH_MAX_LEN];
    char old[2u * PATH_MAX_LEN];
    char own[2u * PATH_MAX_LEN];
    VerbaLinea path_line = {path, EMBED_SIZEOF(path), 0ULL};
    VerbaLinea old_line = {old, EMBED_SIZEOF(old), 0ULL};
    VerbaLinea own_line = {own, EMBED_SIZEOF(own), 0ULL};
    mmgr_line_put(&path_line, args->into);
    mmgr_line_put(&path_line, "/settings.json");
    const unsigned long long old_length =
        EMBED_CALL(settings_home_escaped, SettingsHomeCtx, .from = args->from, .line = &old_line);
    if ((mmgr_line_finish(&path_line) == 0ULL) || (old_length == 0ULL) ||
        (EMBED_CALL(settings_home_escaped, SettingsHomeCtx, .from = args->to, .line = &own_line) == 0ULL))
    {
        return 0;
    }
    if (!EMBED_CALL(query_path_seconds_internal.is_file, QueryPathSecondsCtx, .path = path))
    {
        return 1;
    }
    unsigned long long size = 0ULL;
    if (!platform_file_read(path, s_settings, SETTINGS_HOME_BYTES, &size))
    {
        return 0;
    }
    s_settings[size] = '\0';
    VerbaLinea moved = {s_moved, EMBED_SIZEOF(s_moved), 0ULL};
    unsigned long long at = 0ULL;
    int any = 0;
    while (at < size)
    {
        const char *const found = cellul.find(
            &(CatenaFinitaCfg){.src = s_settings + at, .cap = size - at, .other = old, .other_cap = EMBED_SIZEOF(old)});
        if (found == EMBED_NULL)
        {
            break;
        }
        // the path found is inside the settings, at `at` or past it
        const unsigned long long place = (unsigned long long)(found - s_settings);
        const unsigned long long end = place + old_length;
        // the folder's name ends at a separator or at the string's end, and a longer name is another folder
        const int named = (s_settings[end] == '/') || (s_settings[end] == '\\') || (s_settings[end] == '"');
        mmgr_line_put_n(&moved, s_settings + at, place - at);
        mmgr_line_put(&moved, named ? own : old);
        any = any || named;
        at = end;
    }
    mmgr_line_put_n(&moved, s_settings + at, size - at);
    const unsigned long long moved_size = mmgr_line_finish(&moved);
    return !any || ((moved_size != 0ULL) && EMBED_CALL(query_path_bytes_size_internal.file_write, QueryPathBytesSizeCtx,
                                                       .path = path, .bytes = s_moved, .size = moved_size));
}

int settings_home_init(const SettingsHomeCfg *args)
{
    char *const own = args->folder_out;
    char shared[PATH_MAX_LEN];
    if (!EMBED_CALL(folder_internal.home_folder, FolderCtx, .folder_out = own))
    {
        own[0] = '\0';
        return 1;
    }
    // where the reader names the folder, the two are one, and there is nothing to copy
    if (!EMBED_CALL(folder_internal.shared_folder, FolderCtx, .folder_out = shared) ||
        cellul.eq(&(CatenaFinitaCfg){.src = own, .other = shared, .cap = PATH_MAX_LEN}) ||
        EMBED_CALL(query_path_seconds_internal.is_folder, QueryPathSecondsCtx, .path = own) ||
        !EMBED_CALL(query_path_seconds_internal.is_folder, QueryPathSecondsCtx, .path = shared))
    {
        return 1;
    }
    // the process's number keeps the copies of two programs that start together apart
    char part[PATH_MAX_LEN];
    VerbaLinea part_line = {part, EMBED_SIZEOF(part), 0ULL};
    mmgr_line_put(&part_line, own);
    mmgr_line_put(&part_line, ".part-");
    mmgr_line_decimal(&part_line, platform_process_id(), 1u);
    const int named = mmgr_line_finish(&part_line) != 0ULL;
    if (named && EMBED_CALL(settings_home_copied, SettingsHomeCtx, .from = shared, .to = part) &&
        EMBED_CALL(settings_home_paths, SettingsHomeCtx, .from = shared, .to = own, .into = part) &&
        EMBED_CALL(query_from_internal.file_rename, QueryFromCtx, .from = part, .to = own))
    {
        return 1;
    }
    if (named)
    {
        (void)EMBED_CALL(query_path_seconds_internal.remove, QueryPathSecondsCtx, .path = part);
    }
    // a program that starts at the same time can put its copy there first
    if (EMBED_CALL(query_path_seconds_internal.is_folder, QueryPathSecondsCtx, .path = own))
    {
        return 1;
    }
    (void)EMBED_CALL(query_name_internal.environment_set, QueryNameCtx, .name = PROGRAM_SETTING "_HOME",
                     .value = shared);
    return 0;
}

// tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
// SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
// bookmarks.c: the tree's bookmarked lines in a list at a fixed bound, each put in and let go by its file and line.
// The list saves them as a JSON array of "path:line" texts in tabvla's folder, and reads them back at the start
#include "bookmarks.h"
#include "saved_list.h"

#include "text/json_tree/json_tree.h"
#include "text/messages/messages.h"

// the key of the tree's bookmarks in tabvla's folder, the tree's path after it
#define BOOKMARKS_KEY "bookmarks:"

// The list: the bookmarks in order, how many there are, and the tree they are for. The process owns it
static CliBookmark s_bookmarks[CLI_BOOKMARKS_MAX];
static unsigned int s_count;
static char s_root[PATH_MAX_LEN];

typedef struct
{
    const char *path;
    unsigned int line;
    VerbaLinea *err_msg;
} BookmarksCtx;

// the place of the bookmark at `path`'s `line`, or s_count where none is there
EMBED_INLINE unsigned int bookmarks_place(const BookmarksCtx *args)
{
    for (unsigned int at = 0u; at < s_count; at += 1u)
    {
        if ((s_bookmarks[at].line == args->line) &&
            cellul.eq(&(CatenaFinitaCfg){.src = s_bookmarks[at].path, .other = args->path, .cap = PATH_MAX_LEN}))
        {
            return at;
        }
    }
    return s_count;
}

// each text of the list into `json`, with a comma between two of them
static void bookmarks_put(VerbaLinea *json)
{
    for (unsigned int at = 0u; at < s_count; at += 1u)
    {
        // the text is the path, a colon and the line from 1
        char place[PATH_MAX_LEN + 16u];
        VerbaLinea placed = {place, EMBED_SIZEOF(place), 0ULL};
        mmgr_line_put(&placed, s_bookmarks[at].path);
        mmgr_line_ch(&placed, ':');
        mmgr_line_decimal(&placed, (unsigned long long)s_bookmarks[at].line + 1ULL, 1u);
        mmgr_line_put(json, (at != 0u) ? "," : "");
        EMBED_CALL(json_tree_text_length.json_quote, JsonTreeTextLengthCfg, .out = json, .text = place,
                   .length = mmgr_line_finish(&placed));
    }
}

// The list saved in tabvla's folder under the tree's key. A quote can double a path, and each bookmark has its line's
// 10 digits at most and its own marks
EMBED_INLINE void bookmarks_saved(const BookmarksCtx *args)
{
    saved_list_write(&(SavedListCfg){.name = BOOKMARKS_KEY,
                                     .root = s_root,
                                     .bytes = (unsigned long long)s_count * ((2ULL * PATH_MAX_LEN) + 16ULL),
                                     .put = bookmarks_put,
                                     .err_msg = args->err_msg});
}

// The saved JSON array of `size` bytes of `text` read into the list, CLI_BOOKMARKS_MAX at most. A text whose path fits
// and whose line after its last colon is a whole number from 1 goes in
static void bookmarks_read(const char *text, unsigned long long size)
{
    Json json;
    EMBED_CALL(json_tree_node_node.json_begin, JsonTreeNodeNodeCfg, .json = &json, .node_json_node_pointer = EMBED_NULL,
               .nodes_max = 0u, .text_out = EMBED_NULL, .text_max = 0ULL);
    char why[ERR_MSG_MAX_LEN];
    VerbaLinea err_msg = {why, EMBED_SIZEOF(why), 0ULL};
    const unsigned int root =
        EMBED_CALL(json_tree_text_size_err_msg.json_alloc, JsonTreeTextSizeErrMsgCfg, .json = &json, .text = text,
                   .size = size, .nodes_more = 0u, .text_more = 0ULL, .err_msg = &err_msg, .owner = g_editor_owner);
    for (unsigned int at = 0u; (root != JSON_NONE) && (s_count < CLI_BOOKMARKS_MAX) &&
                               (EMBED_CALL(json_tree_array_index.json_item, JsonTreeArrayIndexCfg, .json_read = &json,
                                           .array = root, .index = at) != JSON_NONE);
         at += 1u)
    {
        unsigned long long length = 0ULL;
        const char *const place =
            EMBED_CALL(json_tree_node_length.json_string, JsonTreeNodeLengthCfg, .json_read = &json,
                       .node = EMBED_CALL(json_tree_array_index.json_item, JsonTreeArrayIndexCfg, .json_read = &json,
                                          .array = root, .index = at),
                       .length_pointer = &length);
        const char *const colon = (place != EMBED_NULL)
                                      ? cellul.chr_last(&(CatenaFinitaCfg){.src = place, .cap = length, .byte = ':'})
                                      : EMBED_NULL;
        const char *end = EMBED_NULL;
        const unsigned long long line =
            (colon != EMBED_NULL) ? cellul.to_ulong(&(TransfiguroCfg){.src = colon + 1, .end = &end}) : 0ULL;
        // the path is the text before the colon, and the line is the whole text after it
        const unsigned long long path_length = (colon != EMBED_NULL) ? (unsigned long long)(colon - place) : 0ULL;
        const int whole = (end != EMBED_NULL) && (end != colon + 1) && (*end == '\0') && (line > 0ULL) &&
                          (line <= 0xffffffffULL) && (path_length != 0ULL) && (path_length < PATH_MAX_LEN);
        if (whole)
        {
            memor.cpy(&(MemoriaCfg){.dst = s_bookmarks[s_count].path, .src = place, .bytes = path_length});
            s_bookmarks[s_count].path[path_length] = '\0';
            // the line is at most 2^32 by the test above, and its place from 0 is below it
            s_bookmarks[s_count].line = (unsigned int)(line - 1ULL);
            s_count += 1u;
        }
    }
    g_platform_guard->buf_release(json.node, mmgr_owner_of_buf(platform_pool_series(), json.node));
}

void cli_bookmarks_begin(const CliBookmarksCfg *args)
{
    s_count = 0u;
    VerbaLinea root = {s_root, EMBED_SIZEOF(s_root), 0ULL};
    mmgr_line_put(&root, (args->root != EMBED_NULL) ? args->root : "");
    if (mmgr_line_finish(&root) != 0ULL)
    {
        saved_list_read(
            &(SavedListCfg){.name = BOOKMARKS_KEY, .root = s_root, .entries = args->entries, .read = bookmarks_read});
    }
}

int cli_bookmarks_toggle(const CliBookmarksCfg *args)
{
    const unsigned int at = EMBED_CALL(bookmarks_place, BookmarksCtx, .path = args->path, .line = args->line);
    if (at < s_count)
    {
        // the bookmarks after it move up a place, the order kept
        for (unsigned int next = at + 1u; next < s_count; next += 1u)
        {
            s_bookmarks[next - 1u] = s_bookmarks[next];
        }
        s_count -= 1u;
        EMBED_CALL(bookmarks_saved, BookmarksCtx, .err_msg = args->err_msg);
        return 0;
    }
    if (s_count == CLI_BOOKMARKS_MAX)
    {
        mmgr_line_put(args->err_msg, command_line_message("bookmarks.project-maximum-number-bookmarks"));
        return -1;
    }
    VerbaLinea retained = {s_bookmarks[s_count].path, PATH_MAX_LEN, 0ULL};
    mmgr_line_put(&retained, args->path);
    if (mmgr_line_finish(&retained) == 0ULL)
    {
        mmgr_line_put(args->err_msg, command_line_message("bookmarks.path-longer-than-bookmark"));
        return -1;
    }
    s_bookmarks[s_count].line = args->line;
    s_count += 1u;
    EMBED_CALL(bookmarks_saved, BookmarksCtx, .err_msg = args->err_msg);
    return 1;
}

int cli_bookmarks_has(const CliBookmarksCfg *args)
{
    return EMBED_CALL(bookmarks_place, BookmarksCtx, .path = args->path, .line = args->line) < s_count;
}

int cli_bookmarks_at(const CliBookmarksCfg *args)
{
    if (args->at >= s_count)
    {
        return 0;
    }
    memor.cpy(&(MemoriaCfg){.dst = args->path_out, .src = s_bookmarks[args->at].path, .bytes = PATH_MAX_LEN});
    *args->line_out = s_bookmarks[args->at].line;
    return 1;
}

unsigned int cli_bookmarks_count(void)
{
    return s_count;
}

// tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
// SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
// sheet_rows.c: the rows of the plugins and of the toolchains. A plugin's row comes from its plugin.json, and a
// toolchain's from the JSON that toolchains_check writes
#include "sheet_rows.h"

#include "../../../../includes/develop/toolchains/toolchains.h"
#include "../plugins/plugins_off.h"
#include "base/callback_cfg/callback_cfg.h"
#include "base/pool/pool.h"
#include "../plugins/plugins_calls.h"
#include "text/json_tree/json_tree.h"
#include "text/messages/messages.h"

// the most bytes of the toolchains found as JSON
#define SHEET_ROWS_FOUND (1u << 20u)

// `text` put into `to`, sized for `capacity`. A text that does not fit loses its end
static void rows_text(char *to, unsigned long long capacity, const char *text)
{
    const unsigned long long whole = cellul.len(&(CatenaFinitaCfg){.src = text, .cap = POOL_BYTES});
    unsigned long long size = (whole < capacity) ? whole : (capacity - 1ULL);
    // a cut goes before a byte that continues a character
    while ((size < whole) && (size != 0ULL) && (((unsigned char)text[size] & 0xC0u) == 0x80u))
    {
        size -= 1ULL;
    }
    memor.cpy(&(MemoriaCfg){.dst = to, .src = text, .bytes = (embed_word)size});
    to[size] = '\0';
}

// a row more of the kind `kind`, all of it zero, or EMBED_NULL where the rows are full
static CliSheetRow *rows_more(CliSheetRows *rows, unsigned int kind)
{
    if (rows->count >= CLI_SHEET_ROWS)
    {
        return EMBED_NULL;
    }
    CliSheetRow *const row = &rows->row[rows->count];
    rows->count += 1u;
    memor.set(&(MemoriaCfg){.dst = row, .val = 0, .bytes = EMBED_SIZEOF(*row)});
    row->kind = kind;
    return row;
}

typedef struct
{
    const Json *json;
    unsigned int node;
    const char *name;
} RowsJsonCtx;

// the member `name` of the object at `node`
EMBED_INLINE unsigned int rows_member(const RowsJsonCtx *args)
{
    return EMBED_CALL(json_tree_object.json_member, JsonTreeObjectCfg, .json_read = args->json, .object = args->node,
                      .name = args->name);
}

// the string member `name` of the object at `node`, empty where it has none
EMBED_INLINE const char *rows_string(const RowsJsonCtx *args)
{
    const char *const text =
        EMBED_CALL(json_tree_node_length.json_string, JsonTreeNodeLengthCfg, .json_read = args->json,
                   .node = rows_member(args), .length_pointer = EMBED_NULL);
    return (text != EMBED_NULL) ? text : "";
}

// 1 where the member `name` of the object at `node` is true
EMBED_INLINE int rows_true(const RowsJsonCtx *args)
{
    return EMBED_CALL(json_tree_node_type.json_is, JsonTreeNodeTypeCfg, .json_read = args->json,
                      .node = rows_member(args), .type = CFG_JSON_TRUE);
}

// ---- the plugins ----

// what the walk of the plugins fills, with the settings that tell which are off
typedef struct
{
    CliSheetRows *rows;
    StateEntries off;
} RowsPlugins;

// The extensions of the plugin at `root`: those that open as its language into the state of the row, and those that
// another plugin opens into `struck`. A plugin that is off opens none, and its row shows them all as its own
static void plugin_extensions(CliSheetRow *row, const Json *json, unsigned int root, int off)
{
    VerbaLinea opened = {row->state, EMBED_SIZEOF(row->state), 0ULL};
    VerbaLinea struck = {row->struck, EMBED_SIZEOF(row->struck), 0ULL};
    const unsigned int list = EMBED_CALL(rows_member, RowsJsonCtx, .json = json, .node = root, .name = "extensions");
    const int has = EMBED_CALL(json_tree_node_type.json_is, JsonTreeNodeTypeCfg, .json_read = json, .node = list,
                               .type = CFG_JSON_ARRAY);
    for (unsigned int at = has ? json->node[list].first : JSON_NONE; at != JSON_NONE; at = json->node[at].next)
    {
        const char *const extension = EMBED_CALL(json_tree_node_length.json_string, JsonTreeNodeLengthCfg,
                                                 .json_read = json, .node = at, .length_pointer = EMBED_NULL);
        char path[NAME_MAX_LEN];
        char language[NAME_MAX_LEN];
        VerbaLinea file = {path, EMBED_SIZEOF(path), 0ULL};
        mmgr_line_put(&file, "a.");
        mmgr_line_put(&file, (extension != EMBED_NULL) ? extension : "");
        if ((extension == EMBED_NULL) || (mmgr_line_finish(&file) == 0ULL))
        {
            continue;
        }
        const int other = !off &&
                          EMBED_CALL(plugins_languages_path.language_for, PluginsLanguagesPathCfg, .path = path,
                                     .id_out = language) &&
                          !cellul.eq(&(CatenaFinitaCfg){.src = language, .other = row->id, .cap = NAME_MAX_LEN});
        VerbaLinea *const line = other ? &struck : &opened;
        mmgr_line_put(line, (line->at != 0ULL) ? " ." : ".");
        mmgr_line_put(line, extension);
    }
    // a list longer than its room shows none of it
    row->state[mmgr_line_finish(&opened)] = '\0';
    row->struck[mmgr_line_finish(&struck)] = '\0';
}

// the languages that a tool plugin checks, into the state of its row
static void plugin_languages(CliSheetRow *row, const Json *json, unsigned int root)
{
    VerbaLinea line = {row->state, EMBED_SIZEOF(row->state), 0ULL};
    const unsigned int list = EMBED_CALL(rows_member, RowsJsonCtx, .json = json, .node = root, .name = "languages");
    const int has = EMBED_CALL(json_tree_node_type.json_is, JsonTreeNodeTypeCfg, .json_read = json, .node = list,
                               .type = CFG_JSON_ARRAY);
    for (unsigned int at = has ? json->node[list].first : JSON_NONE; at != JSON_NONE; at = json->node[at].next)
    {
        const char *const language = EMBED_CALL(json_tree_node_length.json_string, JsonTreeNodeLengthCfg,
                                                .json_read = json, .node = at, .length_pointer = EMBED_NULL);
        mmgr_line_put(&line, (line.at != 0ULL) ? ", " : command_line_message("sheet.checks"));
        mmgr_line_put(&line, (language != EMBED_NULL) ? language : "");
    }
    row->state[mmgr_line_finish(&line)] = '\0';
}

static void plugin_row(const EachPluginCfg *args)
{
    RowsPlugins *const plugins = args->context;
    const Plugin *const plugin = args->plugin;
    CliSheetRow *const row = rows_more(plugins->rows, CLI_SHEET_ROW_ITEM);
    if (row == EMBED_NULL)
    {
        return;
    }
    rows_text(row->id, EMBED_SIZEOF(row->id), plugin->id);
    rows_text(row->title, EMBED_SIZEOF(row->title), plugin->id);
    rows_text(row->detail, EMBED_SIZEOF(row->detail),
              (plugin->folder != EMBED_NULL) ? plugin->folder : command_line_message("sheet.with-tabvla"));
    const int off = EMBED_CALL(plugins_off_table.is, PluginsOffCfg, .entries = &plugins->off, .id = plugin->id);
    row->mark = off ? CLI_SHEET_MARK_OFF : CLI_SHEET_MARK_ON;
    char why[ERR_MSG_MAX_LEN];
    VerbaLinea err_msg = {why, EMBED_SIZEOF(why), 0ULL};
    Json json;
    EMBED_CALL(json_tree_node_node.json_begin, JsonTreeNodeNodeCfg, .json = &json, .node_json_node_pointer = EMBED_NULL,
               .nodes_max = 0u, .text_out = EMBED_NULL, .text_max = 0ULL);
    const unsigned int root = EMBED_CALL(json_tree_text_size_err_msg.json_alloc, JsonTreeTextSizeErrMsgCfg,
                                         .json = &json, .text = plugin->text, .size = plugin->size, .nodes_more = 0u,
                                         .text_more = 0ULL, .err_msg = &err_msg, .owner = g_plugins_owner);
    if (root == JSON_NONE)
    {
        // a plugin that does not read has its fault in place of what it opens
        rows_text(row->state, EMBED_SIZEOF(row->state), (mmgr_line_finish(&err_msg) != 0ULL) ? why : "");
        row->mark = off ? CLI_SHEET_MARK_OFF : CLI_SHEET_MARK_MISSING;
    }
    else
    {
        const char *const name = EMBED_CALL(rows_string, RowsJsonCtx, .json = &json, .node = root, .name = "name");
        rows_text(row->title, EMBED_SIZEOF(row->title), (name[0] != '\0') ? name : plugin->id);
        VerbaLinea note = {row->note, EMBED_SIZEOF(row->note), 0ULL};
        mmgr_line_put(&note, plugin->id);
        mmgr_line_ch(&note, ' ');
        mmgr_line_put(&note, EMBED_CALL(rows_string, RowsJsonCtx, .json = &json, .node = root, .name = "version"));
        row->note[mmgr_line_finish(&note)] = '\0';
        const char *const type = EMBED_CALL(rows_string, RowsJsonCtx, .json = &json, .node = root, .name = "type");
        if (cellul.eq(&(CatenaFinitaCfg){.src = type, .other = "tool", .cap = NAME_MAX_LEN}))
        {
            plugin_languages(row, &json, root);
        }
        else
        {
            plugin_extensions(row, &json, root, off);
        }
    }
    g_platform_guard->buf_release(json.node, mmgr_owner_of_buf(platform_pool_series(), json.node));
}

void cli_sheet_rows_plugins(CliSheetRows *rows)
{
    rows->count = 0u;
    RowsPlugins plugins = {rows, plugins_off_alloc()};
    plugins_files_each(&(PluginsEachCfg){.each = plugin_row, .context = &plugins});
    plugins_off_release(&plugins.off);
}

// ---- the toolchains ----

// what the walk of the groups fills, and the tree of the toolchains found
typedef struct
{
    CliSheetRows *rows;
    const Json *json;
    unsigned int found;
} RowsToolchains;

// A state of a toolchain. It has the name in the JSON, the ID of its text and its mark. Then the first two acts of its
// row
typedef struct
{
    const char *name;
    const char *text;
    unsigned int mark;
    unsigned int act[2];
} RowsState;

static const RowsState s_rows_states[6] = {
    {"path", "sheet.state-path", CLI_SHEET_MARK_GOOD, {CLI_SHEET_ACT_CHOOSE, CLI_SHEET_ACT_PAGE}},
    {"chosen", "sheet.state-chosen", CLI_SHEET_MARK_GOOD, {CLI_SHEET_ACT_CHOOSE, CLI_SHEET_ACT_FORGET}},
    {"env", "sheet.state-env", CLI_SHEET_MARK_GOOD, {CLI_SHEET_ACT_CHOOSE, CLI_SHEET_ACT_PAGE}},
    {"tree", "sheet.state-tree", CLI_SHEET_MARK_GOOD, {CLI_SHEET_ACT_CHOOSE, CLI_SHEET_ACT_PAGE}},
    {"found", "sheet.state-found", CLI_SHEET_MARK_PART, {CLI_SHEET_ACT_PATH, CLI_SHEET_ACT_USE}},
    // the last is for a tool that no search found
    {"missing", "sheet.state-missing", CLI_SHEET_MARK_MISSING, {CLI_SHEET_ACT_CHOOSE, CLI_SHEET_ACT_PAGE}},
};

static void toolchain_row(const RowsToolchains *list, unsigned int tool)
{
    const Json *const json = list->json;
    CliSheetRow *const row = rows_more(list->rows, CLI_SHEET_ROW_ITEM);
    if (row == EMBED_NULL)
    {
        return;
    }
    const char *const name = EMBED_CALL(rows_string, RowsJsonCtx, .json = json, .node = tool, .name = "state");
    const RowsState *state = &s_rows_states[5];
    for (unsigned int at = 0u; at < 5u; at += 1u)
    {
        state = cellul.eq(&(CatenaFinitaCfg){.src = name, .other = s_rows_states[at].name, .cap = NAME_MAX_LEN})
                    ? &s_rows_states[at]
                    : state;
    }
    rows_text(row->id, EMBED_SIZEOF(row->id),
              EMBED_CALL(rows_string, RowsJsonCtx, .json = json, .node = tool, .name = "id"));
    rows_text(row->title, EMBED_SIZEOF(row->title),
              EMBED_CALL(rows_string, RowsJsonCtx, .json = json, .node = tool, .name = "name"));
    rows_text(row->note, EMBED_SIZEOF(row->note),
              EMBED_CALL(rows_string, RowsJsonCtx, .json = json, .node = tool, .name = "for"));
    rows_text(row->detail, EMBED_SIZEOF(row->detail),
              EMBED_CALL(rows_string, RowsJsonCtx, .json = json, .node = tool, .name = "program"));
    const char *const version = EMBED_CALL(rows_string, RowsJsonCtx, .json = json, .node = tool, .name = "version");
    VerbaLinea line = {row->state, EMBED_SIZEOF(row->state), 0ULL};
    mmgr_line_put(&line, command_line_message(state->text));
    mmgr_line_put(&line, (version[0] != '\0') ? ", " : "");
    mmgr_line_put(&line, version);
    if (mmgr_line_finish(&line) == 0ULL)
    {
        rows_text(row->state, EMBED_SIZEOF(row->state), command_line_message(state->text));
    }
    row->mark = state->mark;
    const int page = EMBED_CALL(rows_string, RowsJsonCtx, .json = json, .node = tool, .name = "install")[0] != '\0';
    const int setup = EMBED_CALL(rows_true, RowsJsonCtx, .json = json, .node = tool, .name = "setup");
    unsigned int acts = 0u;
    for (unsigned int at = 0u; at < 2u; at += 1u)
    {
        unsigned int act = state->act[at];
        if (act == CLI_SHEET_ACT_PAGE)
        {
            // The makers of some tools give a line that installs them. A tool that no search found then goes in by it
            const int by_line = setup && (state->mark == CLI_SHEET_MARK_MISSING);
            const unsigned int opened = page ? CLI_SHEET_ACT_PAGE : CLI_SHEET_ACT_NONE;
            act = by_line ? CLI_SHEET_ACT_INSTALL : opened;
        }
        if (act != CLI_SHEET_ACT_NONE)
        {
            row->act[acts] = act;
            acts += 1u;
        }
    }
    if (EMBED_CALL(rows_true, RowsJsonCtx, .json = json, .node = tool, .name = "added"))
    {
        row->act[acts] = CLI_SHEET_ACT_REMOVE;
    }
}

// a group and each toolchain in it. The reader can take a group with none out again
static void toolchain_group(const EachGroupCfg *args)
{
    const RowsToolchains *const list = args->context;
    CliSheetRow *const row = rows_more(list->rows, CLI_SHEET_ROW_GROUP);
    if (row == EMBED_NULL)
    {
        return;
    }
    rows_text(row->title, EMBED_SIZEOF(row->title), args->group);
    const unsigned int before = list->rows->count;
    for (unsigned int tool = list->json->node[list->found].first; tool != JSON_NONE; tool = list->json->node[tool].next)
    {
        if (cellul.eq(&(CatenaFinitaCfg){
                .src = EMBED_CALL(rows_string, RowsJsonCtx, .json = list->json, .node = tool, .name = "group"),
                .other = args->group,
                .cap = POOL_BYTES}))
        {
            toolchain_row(list, tool);
        }
    }
    row->act[0] = (list->rows->count == before) ? CLI_SHEET_ACT_GROUP_REMOVE : CLI_SHEET_ACT_NONE;
}

void cli_sheet_rows_toolchains(CliSheetRows *rows, int versions)
{
    rows->count = 0u;
    PlatformText text;
    platform_text_begun(&text, SHEET_ROWS_FOUND, platform_place_g_toolchains_words_owner, PLATFORM_TIER_TEMPORARY);
    EMBED_CALL(toolchains_versions.check, ToolchainsVersionsCfg, .versions = versions, .seen = EMBED_NULL,
               .context_read = EMBED_NULL, .out = &text.line);
    const unsigned long long size = (mmgr_line_finish(&text.line) != 0ULL) ? platform_text_size(&text) : 0ULL;
    char why[ERR_MSG_MAX_LEN];
    VerbaLinea err_msg = {why, EMBED_SIZEOF(why), 0ULL};
    Json json;
    EMBED_CALL(json_tree_node_node.json_begin, JsonTreeNodeNodeCfg, .json = &json, .node_json_node_pointer = EMBED_NULL,
               .nodes_max = 0u, .text_out = EMBED_NULL, .text_max = 0ULL);
    RowsToolchains list = {rows, &json, JSON_NONE};
    if (size != 0ULL)
    {
        list.found = EMBED_CALL(json_tree_text_size_err_msg.json_alloc, JsonTreeTextSizeErrMsgCfg, .json = &json,
                                .text = text.cell, .size = size, .nodes_more = 0u, .text_more = 0ULL,
                                .err_msg = &err_msg, .owner = g_toolchains_words_owner);
    }
    platform_text_ended(&text);
    if (EMBED_CALL(json_tree_node_type.json_is, JsonTreeNodeTypeCfg, .json_read = &json, .node = list.found,
                   .type = CFG_JSON_ARRAY))
    {
        EMBED_CALL(toolchains_each.groups, ToolchainsEachCfg, .each = toolchain_group, .context = &list);
    }
    g_platform_guard->buf_release(json.node, mmgr_owner_of_buf(platform_pool_series(), json.node));
}

void cli_sheet_rows_versions(CliSheetRows *rows, const CliSheetRows *from)
{
    for (unsigned int at = 0u; at < from->count; at += 1u)
    {
        const CliSheetRow *const source = &from->row[at];
        for (unsigned int to = 0u; (source->kind == CLI_SHEET_ROW_ITEM) && (to < rows->count); to += 1u)
        {
            CliSheetRow *const row = &rows->row[to];
            if (cellul.eq(&(CatenaFinitaCfg){.src = row->id, .other = source->id, .cap = CLI_SHEET_ID}) &&
                cellul.eq(&(CatenaFinitaCfg){.src = row->detail, .other = source->detail, .cap = CLI_SHEET_DETAIL}) &&
                (row->mark == source->mark))
            {
                memor.cpy(&(MemoriaCfg){.dst = row->state, .src = source->state, .bytes = EMBED_SIZEOF(row->state)});
                break;
            }
        }
    }
}

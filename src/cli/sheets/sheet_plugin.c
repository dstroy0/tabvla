// tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
// SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
// sheet_plugin.c: the answers of the form of New Language Plugin read as one JSON tree, and the plugin that they give.
// The generator of `imp file new-plugin` drafts and writes the plugin from the same tree. Thus the form and the command
// make the same files
#include "sheet_plugin.h"

#include "../plugins/plugins_preview.h"
#include "../editor/document_calls.h"
#include "text/messages/messages.h"
#include "text/text.h"

// the name that the colorer keeps the grammar of the draft under
#define SHEET_PLUGIN_GRAMMAR "sheet:grammar"
// the most bytes of the answers as JSON. A byte of a field is six bytes at most
#define SHEET_PLUGIN_ANSWERS ((CLI_SHEET_PLUGIN_FIELDS * PATH_MAX_LEN * 6ULL) + 1024ULL)

// the most colors of a palette, and the bytes of the name of a token and of its color, as palette.h bounds them
#define SHEET_PLUGIN_COLORS 96u
#define SHEET_PLUGIN_COLOR 48u

// The palette of the last preview: the name of each token with its color. The thread of the view alone reads and writes
// it
static struct
{
    unsigned int count;
    char name[SHEET_PLUGIN_COLORS][SHEET_PLUGIN_COLOR];
    char value[SHEET_PLUGIN_COLORS][SHEET_PLUGIN_COLOR];
} s_colors;

// ---- the answers ----

// `text`, `length` bytes of it, as a string of JSON after `out`
static void answers_quoted(VerbaLinea *out, const char *text, unsigned long long length)
{
    EMBED_CALL(json_tree_text_length.json_quote, JsonTreeTextLengthCfg, .out = out, .text = text, .length = length);
}

// the member `name` with the text of `field` after `out`
static void answers_text(VerbaLinea *out, const char *name, const CliSheetField *field)
{
    mmgr_line_ch(out, ',');
    answers_quoted(out, name, cellul.len(&(CatenaFinitaCfg){.src = name, .cap = NAME_MAX_LEN}));
    mmgr_line_ch(out, ':');
    answers_quoted(out, field->text, field->length);
}

// the member `name` with the list of `field` after `out`. A comma ends each part of it, and an empty part goes out
static void answers_list(VerbaLinea *out, const char *name, const CliSheetField *field)
{
    mmgr_line_ch(out, ',');
    answers_quoted(out, name, cellul.len(&(CatenaFinitaCfg){.src = name, .cap = NAME_MAX_LEN}));
    mmgr_line_put(out, ":[");
    const char *separator = "";
    unsigned long long at = 0ULL;
    while (at < field->length)
    {
        const unsigned long long end = EMBED_CALL(text_at_size_classes.to_any, TextAtSizeClassesCfg,
                                                  .text = field->text, .at = at, .size = field->length, .set = ",");
        unsigned long long from = 0ULL;
        unsigned long long to = 0ULL;
        EMBED_CALL(text_size_from_u_64s.trim, TextSizeFromU64sCfg, .text = field->text + at, .size = end - at,
                   .from_u64s = &from, .to_u64s = &to);
        if (to > from)
        {
            mmgr_line_put(out, separator);
            answers_quoted(out, field->text + at + from, to - from);
            separator = ",";
        }
        at = end + 1ULL;
    }
    mmgr_line_ch(out, ']');
}

// The answers of the fields of `sheet` read into `json`: their node, or JSON_NONE with why given. The caller gives the
// tree back with answers_ended
static unsigned int answers_read(const CliSheet *sheet, Json *json, VerbaLinea *err_msg)
{
    static const struct
    {
        const char *name;
        unsigned int field;
        int list;
    } s_answers[9] = {{"name", CLI_SHEET_PLUGIN_NAME, 0},
                      {"id", CLI_SHEET_PLUGIN_ID, 0},
                      {"from", CLI_SHEET_PLUGIN_FROM, 0},
                      {"lineComment", CLI_SHEET_PLUGIN_LINE, 0},
                      {"extensions", CLI_SHEET_PLUGIN_EXTENSIONS, 1},
                      {"keywords", CLI_SHEET_PLUGIN_KEYWORDS, 1},
                      {"types", CLI_SHEET_PLUGIN_TYPES, 1},
                      {"constants", CLI_SHEET_PLUGIN_CONSTANTS, 1},
                      {"quotes", CLI_SHEET_PLUGIN_QUOTES, 1}};
    EMBED_CALL(json_tree_node_node.json_begin, JsonTreeNodeNodeCfg, .json = json, .node_json_node_pointer = EMBED_NULL,
               .nodes_max = 0u, .text_out = EMBED_NULL, .text_max = 0ULL);
    PlatformText text;
    platform_text_begun(&text, SHEET_PLUGIN_ANSWERS, platform_place_g_plugins_owner, PLATFORM_TIER_TEMPORARY);
    if (text.cell == EMBED_NULL)
    {
        mmgr_line_put(err_msg, command_line_message("plugins-draft.not-enough-memory-plugin"));
        return JSON_NONE;
    }
    // the pair of the block comment is there where the form has both of its parts
    const CliSheetField *const opens = &sheet->field[CLI_SHEET_PLUGIN_OPENS];
    const CliSheetField *const closes = &sheet->field[CLI_SHEET_PLUGIN_CLOSES];
    mmgr_line_put(&text.line, "{\"blockComment\":[");
    if ((opens->length != 0ULL) && (closes->length != 0ULL))
    {
        answers_quoted(&text.line, opens->text, opens->length);
        mmgr_line_ch(&text.line, ',');
        answers_quoted(&text.line, closes->text, closes->length);
    }
    mmgr_line_ch(&text.line, ']');
    for (unsigned int at = 0u; at < (EMBED_SIZEOF(s_answers) / EMBED_SIZEOF(s_answers[0])); at += 1u)
    {
        const CliSheetField *const field = &sheet->field[s_answers[at].field];
        if (s_answers[at].list)
        {
            answers_list(&text.line, s_answers[at].name, field);
        }
        else
        {
            answers_text(&text.line, s_answers[at].name, field);
        }
    }
    mmgr_line_ch(&text.line, '}');
    const unsigned int root =
        mmgr_line_ok(&text.line)
            ? EMBED_CALL(json_tree_text_size_err_msg.json_alloc, JsonTreeTextSizeErrMsgCfg, .json = json,
                         .text = text.cell, .size = platform_text_size(&text), .nodes_more = 0u, .text_more = 0ULL,
                         .err_msg = err_msg, .owner = g_plugins_owner)
            : JSON_NONE;
    platform_text_ended(&text);
    return root;
}

static void answers_ended(Json *json)
{
    g_platform_guard->buf_release(json->node, mmgr_owner_of_buf(platform_pool_series(), json->node));
    EMBED_CALL(json_tree_node_node.json_begin, JsonTreeNodeNodeCfg, .json = json, .node_json_node_pointer = EMBED_NULL,
               .nodes_max = 0u, .text_out = EMBED_NULL, .text_max = 0ULL);
}

// ---- the preview ----

// The text that `write` makes of the plugin `plugin` of `json`, stored under `key` in the colors of `grammar`. The
// count of its lines goes into `lines`. 1, or 0 where the store or the cells cannot take it
static int preview_stored(const Json *json, unsigned int plugin, void (*write)(const PluginsJsonOutCfg *args),
                          const char *key, const char *grammar, unsigned long long *lines)
{
    PlatformText text;
    platform_text_begun(&text, PLUGIN_TEXT_CAPACITY, platform_place_g_plugins_owner, PLATFORM_TIER_TEMPORARY);
    if (text.cell == EMBED_NULL)
    {
        return 0;
    }
    EMBED_CALL(write, PluginsJsonOutCfg, .json = json, .plugin = plugin, .out = &text.line);
    // each text ends in a newline, and the store would count an empty line after it
    const unsigned long long size = mmgr_line_ok(&text.line) ? platform_text_size(&text) : 0ULL;
    EditorShape shape = {0ULL, 0ULL};
    const int stored = (size > 1ULL) && EMBED_CALL(document_text.store, DocumentTextCfg, .text = text.cell,
                                                   .size = size - 1ULL, .key = key, .shape = &shape);
    platform_text_ended(&text);
    if (stored)
    {
        (void)EMBED_CALL(document_key_grammar.colored_by, DocumentKeyGrammarCfg, .key = key, .grammar = grammar);
        *lines = shape.lines;
    }
    return stored;
}

// the draft of the answers `spec` of `json` made in `draft`: the node of the plugin, or JSON_NONE with why given
static unsigned int preview_drafted(const Json *json, unsigned int spec, Json *draft, VerbaLinea *err_msg)
{
    const unsigned int answers = EMBED_CALL(plugins_err_msg_json_spec.draft_tree, PluginsErrMsgJsonSpecCfg,
                                            .draft = draft, .json = json, .spec = spec, .err_msg = err_msg);
    return (answers != JSON_NONE) ? EMBED_CALL(plugins_err_msg_json_spec_type.draft, PluginsErrMsgJsonSpecTypeCfg,
                                               .json_out = draft, .spec = answers, .err_msg = err_msg)
                                  : JSON_NONE;
}

// `text` into `out`, sized for SHEET_PLUGIN_COLOR. 1, or 0 where it does not fit
static int color_text(char *out, const char *text)
{
    VerbaLinea line = {out, SHEET_PLUGIN_COLOR, 0ULL};
    mmgr_line_put(&line, text);
    const unsigned long long length = mmgr_line_finish(&line);
    out[length] = '\0';
    return length != 0ULL;
}

// the palette of the plugin `plugin` of `json` kept as that of the preview. A color that does not fit goes out, as a
// palette of the window leaves it out
static void preview_colors(const Json *json, unsigned int plugin)
{
    const unsigned int palette = EMBED_CALL(json_tree_object.json_member, JsonTreeObjectCfg, .json_read = json,
                                            .object = plugin, .name = "palette");
    const int has = EMBED_CALL(json_tree_node_type.json_is, JsonTreeNodeTypeCfg, .json_read = json, .node = palette,
                               .type = CFG_JSON_OBJECT);
    s_colors.count = 0u;
    for (unsigned int at = has ? json->node[palette].first : JSON_NONE;
         (at != JSON_NONE) && (s_colors.count < SHEET_PLUGIN_COLORS); at = json->node[at].next)
    {
        const char *const value = EMBED_CALL(json_tree_node_length.json_string, JsonTreeNodeLengthCfg,
                                             .json_read = json, .node = at, .length_pointer = EMBED_NULL);
        const int kept = (value != EMBED_NULL) &&
                         color_text(s_colors.name[s_colors.count], json->text + json->node[at].key) &&
                         color_text(s_colors.value[s_colors.count], value);
        s_colors.count += kept ? 1u : 0u;
    }
}

void cli_sheet_plugin_colors(PluginColorEach each, void *context)
{
    for (unsigned int at = 0u; at < s_colors.count; at += 1u)
    {
        each(&(PluginColorCfg){.context = context, .name = s_colors.name[at], .value = s_colors.value[at]});
    }
}

int cli_sheet_plugin_read(CliSheet *sheet, VerbaLinea *err_msg)
{
    Json json;
    Json draft = {0};
    const unsigned int spec = answers_read(sheet, &json, err_msg);
    const unsigned int plugin = (spec != JSON_NONE) ? preview_drafted(&json, spec, &draft, err_msg) : JSON_NONE;
    int read = 0;
    if (plugin != JSON_NONE)
    {
        const char *const id = EMBED_CALL(json_tree_node_length.json_string, JsonTreeNodeLengthCfg, .json_read = &draft,
                                          .node = EMBED_CALL(json_tree_object.json_member, JsonTreeObjectCfg,
                                                             .json_read = &draft, .object = plugin, .name = "id"),
                                          .length_pointer = EMBED_NULL);
        char json_grammar[NAME_MAX_LEN];
        read = EMBED_CALL(plugins_preview.store, PluginsPreviewCfg, .json = &draft, .plugin = plugin,
                          .id = (id != EMBED_NULL) ? id : "", .key = SHEET_PLUGIN_GRAMMAR, .err_msg = err_msg);
        // with the plugin of JSON off, the text of plugin.json has no colors
        char unread[ERR_MSG_MAX_LEN];
        VerbaLinea no_colors = {unread, EMBED_SIZEOF(unread), 0ULL};
        if (!EMBED_CALL(plugins_id_key.grammar_store, PluginsIdKeyCfg, .id = "json", .key = json_grammar,
                        .err_msg = &no_colors))
        {
            json_grammar[0] = '\0';
        }
        const int stored =
            read &&
            preview_stored(&draft, plugin, plugins_sample_get, CLI_SHEET_SAMPLE_KEY, SHEET_PLUGIN_GRAMMAR,
                           &sheet->sample_lines) &&
            preview_stored(&draft, plugin, plugins_text_get, CLI_SHEET_PLUGIN_KEY, json_grammar, &sheet->text_lines);
        if (read && !stored)
        {
            mmgr_line_put(err_msg, command_line_message("plugins-draft.not-enough-memory-plugin"));
        }
        if (stored)
        {
            preview_colors(&draft, plugin);
            sheet->drafts += 1u;
        }
        read = stored;
    }
    answers_ended(&draft);
    answers_ended(&json);
    return read;
}

int cli_sheet_plugin_created(const CliSheet *sheet, char *folder, VerbaLinea *err_msg)
{
    Json json;
    const unsigned int spec = answers_read(sheet, &json, err_msg);
    const int created =
        (spec != JSON_NONE) && EMBED_CALL(plugins_err_msg.create, PluginsErrMsgCfg, .json = &json, .spec = spec,
                                          .replace = sheet->replace, .folder = folder, .err_msg = err_msg);
    answers_ended(&json);
    return created;
}

void cli_sheet_plugin_ended(void)
{
    EMBED_CALL(editor_document.release, DocumentCfg, .key = CLI_SHEET_SAMPLE_KEY);
    EMBED_CALL(editor_document.release, DocumentCfg, .key = CLI_SHEET_PLUGIN_KEY);
}

// ---- the plugin to start from ----

// the id sought from, the way, and the nearest id that way so far, empty for none
typedef struct
{
    const char *id;
    int way;
    char *next;
} SheetPluginNext;

// below 0 where `one` comes before `other`, 0 where they are the same, else above 0
static int next_order(const char *one, const char *other)
{
    return EMBED_CALL(text_size_one.order, TextSizeOneCfg, .one = one, .other_pointer = other);
}

static void next_each(const EachPluginCfg *args)
{
    const SheetPluginNext *const sought = args->context;
    const char *const id = args->plugin->id;
    const Json *const json = args->plugin->json;
    const unsigned int root = (json != EMBED_NULL) ? args->plugin->root : JSON_NONE;
    const unsigned int grammar = (root != JSON_NONE) ? EMBED_CALL(json_tree_object.json_member, JsonTreeObjectCfg,
                                                                  .json_read = json, .object = root, .name = "grammar")
                                                     : JSON_NONE;
    // the nearest id past the one sought from, the first one that way where that is empty
    const int past = (sought->id[0] == '\0') || ((next_order(id, sought->id) * sought->way) > 0);
    const int nearer = (sought->next[0] == '\0') || ((next_order(id, sought->next) * sought->way) < 0);
    if ((grammar != JSON_NONE) && past && nearer)
    {
        VerbaLinea line = {sought->next, NAME_MAX_LEN, 0ULL};
        mmgr_line_put(&line, id);
        sought->next[mmgr_line_finish(&line)] = '\0';
    }
}

void cli_sheet_plugin_next(const char *id, int way, char *next)
{
    next[0] = '\0';
    SheetPluginNext sought = {id, way, next};
    EMBED_CALL(plugins_each_table.each, PluginsEachCfg, .each = next_each, .context = &sought);
}

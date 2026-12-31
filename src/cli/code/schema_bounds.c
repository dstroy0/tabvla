// tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
// SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
// schema_bounds.c: a number checked against `minimum`, `maximum`, `exclusiveMinimum`, `exclusiveMaximum` and
// `multipleOf`, with draft 4's boolean exclusive bounds read beside them. The call reports the last bound that it
// passes. Also a string checked against `minLength` and `maxLength`, counted in characters, and `pattern`
#include "text/messages/messages.h"
#include "schema_internal.h"

// How a number answers one keyword that bounds it. The first two fail a number below the bound, and one above it. The
// next two also fail the bound itself. The last fails a number that is no multiple of the bound
enum
{
    BOUNDS_BELOW,
    BOUNDS_ABOVE,
    BOUNDS_NOT_ABOVE,
    BOUNDS_NOT_BELOW,
    BOUNDS_NOT_MULTIPLE
};

// A keyword that bounds a number, how it fails one, and the message of a number that fails. Draft 4 has a boolean
// beside two of them, which takes the bound itself out. That keyword and its message are here too, and EMBED_NULL where
// none is
typedef struct
{
    const char *name;
    unsigned int fails;
    const char *message;
    const char *draft4;
    const char *draft4_message;
} SchemaBound;

static const SchemaBound s_bounds[5] = {
    {.name = "minimum",
     .fails = BOUNDS_BELOW,
     .message = "schema-bounds.below-minimum",
     .draft4 = "exclusiveMinimum",
     .draft4_message = "schema-bounds.below-minimum-exclusive"},
    {.name = "maximum",
     .fails = BOUNDS_ABOVE,
     .message = "schema-bounds.above-maximum",
     .draft4 = "exclusiveMaximum",
     .draft4_message = "schema-bounds.above-maximum-exclusive"},
    {.name = "exclusiveMinimum", .fails = BOUNDS_NOT_ABOVE, .message = "schema-bounds.not-above"},
    {.name = "exclusiveMaximum", .fails = BOUNDS_NOT_BELOW, .message = "schema-bounds.not-below"},
    {.name = "multipleOf", .fails = BOUNDS_NOT_MULTIPLE, .message = "schema-bounds.not-multiple"}};

// Whether `number` fails the bound `bound` of the way `fails`. `exclusive` takes the bound itself out of a minimum or a
// maximum. A divisor at 0 or below is no bound, and one with more digits than an exact decimal divides by checks
// nothing
static int bounds_failed(const ExactDecimal *number, const ExactDecimal *bound, unsigned int fails, int exclusive)
{
    if (fails == BOUNDS_NOT_MULTIPLE)
    {
        int multiple = 1;
        return (bound->sign > 0) && (exact_decimal_multiple(number, bound, &multiple) == EXACT_DECIMAL_MADE) &&
               !multiple;
    }
    const int order = exact_decimal_compare(number, bound);
    const int below = (fails == BOUNDS_BELOW) || (fails == BOUNDS_NOT_ABOVE);
    const int closed = exclusive || (fails == BOUNDS_NOT_ABOVE) || (fails == BOUNDS_NOT_BELOW);
    return (below ? (order < 0) : (order > 0)) || (closed && (order == 0));
}

void cli_schema_number_check(const CliSchemaBaseMapCtx *args)
{
    const Json *const json = &args->check->store->json;
    const CliSchemaRead *const read = args->check->read;
    const CliSchemaNode *const one = &read->node[args->node];
    ExactDecimal number;
    if (!cli_schema_file_number(read, one, &number))
    {
        return;
    }
    VerbaLinea msg = EMBED_CALL(cli_builds_lines.build_msg_line, CliBuildsLinesCfg, .found = args->check->found);
    for (unsigned int at = 0u; at < (EMBED_SIZEOF(s_bounds) / EMBED_SIZEOF(s_bounds[0])); at += 1u)
    {
        const SchemaBound *const row = &s_bounds[at];
        const unsigned int node = EMBED_CALL(cli_schema_json_internal.get, CliSchemaJsonCtx, .work = args->work,
                                             .json = json, .map = args->map, .name = row->name);
        const int exclusive =
            (row->draft4 != EMBED_NULL) &&
            EMBED_CALL(cli_schema_json_node_internal.schema_true, CliSchemaJsonNodeCtx, .work = args->work,
                       .json = json,
                       .node = EMBED_CALL(cli_schema_json_internal.get, CliSchemaJsonCtx, .work = args->work,
                                          .json = json, .map = args->map, .name = row->draft4));
        ExactDecimal bound;
        if (!EMBED_CALL(cli_schema_json_node_internal.number, CliSchemaJsonNodeCtx, .work = args->work, .json = json,
                        .node = node, .exact = &bound) ||
            !bounds_failed(&number, &bound, row->fails, exclusive))
        {
            continue;
        }
        char shown[2][64];
        VerbaLinea number_line = {shown[0], EMBED_SIZEOF(shown[0]), 0ULL};
        VerbaLinea bound_line = {shown[1], EMBED_SIZEOF(shown[1]), 0ULL};
        EMBED_CALL(cli_schema_out_internal.number_show, CliSchemaOutCtx, .work = args->work, .out = &number_line,
                   .text = read->text + one->from, .size = one->to - one->from);
        EMBED_CALL(cli_schema_out_internal.number_show, CliSchemaOutCtx, .work = args->work, .out = &bound_line,
                   .text = json->text + json->node[node].text, .size = json->node[node].length);
        (void)mmgr_line_finish(&number_line);
        (void)mmgr_line_finish(&bound_line);
        // the finding names the last bound that the number fails
        msg.at = 0ULL;
        command_line_message_put(&(MessageCfg){.id = exclusive ? row->draft4_message : row->message,
                                               .out = &msg,
                                               .names = (const char *const[]){"number", "bound"},
                                               .values = (const char *const[]){shown[0], shown[1]},
                                               .count = 2u});
    }
    if (msg.at > 0u)
    {
        (void)EMBED_CALL(cli_builds_lines.build_finding, CliBuildsLinesCfg, .found = args->check->found,
                         .message = &msg, .lines = args->check->lines, .from = one->from, .to = one->to,
                         .severity = CLI_BUILD_WARNING, .code = "schema-range");
    }
}

void cli_schema_text_check(const CliSchemaBaseMapCtx *args)
{
    const Json *const json = &args->check->store->json;
    const CliSchemaNode *const one = &args->check->read->node[args->node];
    const char *const text = EMBED_CALL(cli_schema_read_at_internal.text, CliSchemaReadAtCtx, .work = args->work,
                                        .read = args->check->read, .at = one->text_at);
    const unsigned long long length =
        EMBED_CALL(text_size_byte.characters, TextSizeByteCfg, .text = text, .size = one->text_size);
    unsigned long long bound = 0ULL;
    if (EMBED_CALL(cli_schema_json_node_value_u_64s_internal.u64, CliSchemaJsonNodeValueU64sCtx, .json = json,
                   .node = EMBED_CALL(cli_schema_json_internal.get, CliSchemaJsonCtx, .work = args->work, .json = json,
                                      .map = args->map, .name = "minLength"),
                   .value_u64s = &bound) &&
        (length < bound))
    {
        VerbaLinea msg = EMBED_CALL(cli_builds_lines.build_msg_line, CliBuildsLinesCfg, .found = args->check->found);
        command_line_message_put(&(MessageCfg){
            .id = "schema-bounds.string-long-shorter-than",
            .out = &msg,
            .number_names = (const char *const[]){"length", "bound"},
            .numbers = (const unsigned long long[]){(unsigned long long)(length), (unsigned long long)(bound)},
            .number_count = 2u});
        (void)EMBED_CALL(cli_builds_lines.build_finding, CliBuildsLinesCfg, .found = args->check->found,
                         .message = &msg, .lines = args->check->lines, .from = one->from, .to = one->to,
                         .severity = CLI_BUILD_WARNING, .code = "schema-length");
    }
    if (EMBED_CALL(cli_schema_json_node_value_u_64s_internal.u64, CliSchemaJsonNodeValueU64sCtx, .json = json,
                   .node = EMBED_CALL(cli_schema_json_internal.get, CliSchemaJsonCtx, .work = args->work, .json = json,
                                      .map = args->map, .name = "maxLength"),
                   .value_u64s = &bound) &&
        (length > bound))
    {
        VerbaLinea msg = EMBED_CALL(cli_builds_lines.build_msg_line, CliBuildsLinesCfg, .found = args->check->found);
        command_line_message_put(&(MessageCfg){
            .id = "schema-bounds.string-long-longer-than",
            .out = &msg,
            .number_names = (const char *const[]){"length", "bound"},
            .numbers = (const unsigned long long[]){(unsigned long long)(length), (unsigned long long)(bound)},
            .number_count = 2u});
        (void)EMBED_CALL(cli_builds_lines.build_finding, CliBuildsLinesCfg, .found = args->check->found,
                         .message = &msg, .lines = args->check->lines, .from = one->from, .to = one->to,
                         .severity = CLI_BUILD_WARNING, .code = "schema-length");
    }
    unsigned long long size = 0ULL;
    const char *const pattern = EMBED_CALL(cli_schema_json_internal.string, CliSchemaJsonCtx, .work = args->work,
                                           .json = json, .map = args->map, .name = "pattern", .size_pointer = &size);
    if ((pattern != EMBED_NULL) &&
        (EMBED_CALL(cli_schema_text_internal.matches, CliSchemaTextCtx, .work = args->work, .pattern = pattern,
                    .pattern_size = size, .text = text, .size = one->text_size) == 0))
    {
        VerbaLinea msg = EMBED_CALL(cli_builds_lines.build_msg_line, CliBuildsLinesCfg, .found = args->check->found);
        mmgr_line_put(&msg, command_line_message("schema-bounds.string-does-not-match"));
        mmgr_line_put_n(&msg, pattern, size);
        mmgr_line_ch(&msg, '`');
        (void)EMBED_CALL(cli_builds_lines.build_finding, CliBuildsLinesCfg, .found = args->check->found,
                         .message = &msg, .lines = args->check->lines, .from = one->from, .to = one->to,
                         .severity = CLI_BUILD_WARNING, .code = "schema-pattern");
    }
}

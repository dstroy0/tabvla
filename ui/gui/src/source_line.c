// tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
// SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
// source_line.c: a line of a stored text drawn a run at a time. The document store has the runs of the line, each with
// its first column in UTF-16 units and the place of its name. The palette gives the color of the name
#include "source_line.h"

#include "../../cli/src/editor/document_calls.h"
#include "text/text.h"

typedef struct
{
    const SourceLineCfg *line;
    unsigned int name;
} SourceLineCtx;

// the color of the run name `name` of the text, from the token colors of the palette
EMBED_INLINE Color line_name_color(const SourceLineCtx *args)
{
    char text[NAME_MAX_LEN];
    VerbaLinea line = {text, EMBED_SIZEOF(text), 0ULL};
    if (!EMBED_CALL(document_names.read, DocumentNamesCfg, .key = args->line->key, .name = args->name, .out = &line))
    {
        return args->line->palette->editor_text;
    }
    const unsigned long long length = mmgr_line_finish(&line);
    return EMBED_CALL(palette_length.token, PaletteLengthCfg, .palette = args->line->palette, .name_read = text,
                      .length = length);
}

unsigned long long source_line_units_bytes(const SourceLineCfg *args)
{
    unsigned long long at = 0ULL;
    unsigned long long units = 0ULL;
    while ((at < args->length) && (units < args->units))
    {
        unsigned long long consumed = 0ULL;
        const unsigned int character = EMBED_CALL(platform_text_at.character, TextAtCfg, .text = args->text,
                                                  .size = args->length, .at = at, .length = &consumed);
        at += (consumed != 0ULL) ? consumed : 1ULL;
        units += (character >= 0x10000u) ? 2ULL : 1ULL;
    }
    return at;
}

void source_line_draw(const SourceLineCfg *args)
{
    const unsigned int runs = EMBED_CALL(document_line_run_table.count, DocumentLineRunCfg, .key = args->key,
                                         .line = args->line, .mirrored = 0);
    const int baseline = EMBED_CALL(glyphs_face.baseline, GlyphsFaceCfg, .face = FACE_CODE, .size = args->size,
                                    .top = args->rect.y, .pixel_height = args->rect.height);
    float x = args->x;
    unsigned long long done = 0ULL;
    unsigned long long done_units = 0ULL;
    Color color = args->palette->editor_text;
    for (unsigned int run = 0u; run <= runs; run += 1u)
    {
        // the first column of the run ends the stretch before it, and the end of the line ends the last
        unsigned int column = 0u;
        unsigned int name = 0u;
        const int has =
            (run < runs) && EMBED_CALL(document_line_run_table.read, DocumentLineRunCfg, .key = args->key,
                                       .line = args->line, .mirrored = 0, .run = run, .column = &column, .name = &name);
        const unsigned long long end =
            has ? (done + EMBED_CALL(source_line_units_bytes, SourceLineCfg, .text = args->text + done,
                                     .length = args->length - done, .units = column - done_units))
                : args->length;
        if (end > done)
        {
            x = EMBED_CALL(glyphs_face_size.text_draw, GlyphsFaceSizeCfg, .raster = args->raster, .face = FACE_CODE,
                           .size = args->size, .x_f32 = x, .y = baseline, .text = args->text + done,
                           .length = end - done, .color = color, .clip = args->clip);
        }
        done = end;
        done_units = has ? column : done_units;
        color = has ? EMBED_CALL(line_name_color, SourceLineCtx, .line = args, .name = name) : color;
    }
}

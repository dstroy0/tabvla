// tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
// SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
// wordmark.c: the name on the raster. The page gives the place, the times and the shape, and the raster does the work.
// The glass of the icon of tabvla is a picture at the em of the name (program_icon.h). The call makes the cuts of
// TABVLA once as incised.js cuts them, into a picture with the lip below them and the shade over both. Each cut is
// widest where the stylus goes in and narrows as it lifts.
//
// The call lays out the funnel once as the name goes. It is a table of where each row of the window reads the icon, and
// how far it bends. The colors of the icon go through the funnel by their alpha, one plane at a time. Thus a pixel at
// the edge of the icon keeps its color, and a frame of the flight puts the spans that the call made
#include "wordmark.h"

#include "base/arith/arith.h"
#include "base/system_calls/system_calls.h"
#include "memoria_operor/memoria_operor.h"
#include "program_icon.h"
#include "window/bar_mark.h"
#include "window/block.h"

#include "window/claim.h"

// the em's clamp(3rem, 7vw, 5.5rem) in the page's pixels and hundredths of the window's width
#define WORDMARK_EM_MIN 48
#define WORDMARK_EM_MAX 88
#define WORDMARK_EM_SHARE 7

// in ems: the side of the icon; the gap between it and TABVLA; TABVLA's height. How far TABVLA's middle is below the
// middle of the icon; and the column's height, the icon and TABVLA with their gap
#define WORDMARK_ICON 2.0f
#define WORDMARK_GAP 0.24f
#define WORDMARK_UNDER_TALL 0.56f
#define WORDMARK_RISE ((WORDMARK_ICON / 2.0f) + WORDMARK_GAP + (WORDMARK_UNDER_TALL / 2.0f))
#define WORDMARK_COLUMN (WORDMARK_ICON + WORDMARK_GAP + WORDMARK_UNDER_TALL)
// the planes of the icon: its blue, its green, its red, and its alpha
#define WORDMARK_PLANES 4u
#define WORDMARK_PLANE_ALPHA 3u
// the part of the name and its segment for the icon as the bar shows it
#define WORDMARK_BAR_SEGMENT 1u

// incised.js on a cap height of 10. The half width of a cut where the stylus goes in and at its tail. The box round the
// word, and how far it is out from the capitals. The most steps of a cut, and the points that a stroke passes
#define WORDMARK_CUT_HEAD 1.0f
#define WORDMARK_CUT_TAIL 0.36f
#define WORDMARK_BOX_WIDE 64.2f
#define WORDMARK_BOX_TALL 12.6f
#define WORDMARK_BOX_EDGE 1.3f
#define WORDMARK_CUT_STEPS 40u
#define WORDMARK_CUT_POINTS 15u
#define WORDMARK_ARC_POINTS 13u
// the pixels that a cut reaches past the box of TABVLA, in the pixels of the page. That is the offset of the shade and
// three widths of its blur. Then the alpha of the lip, --open-fg at 36%
#define WORDMARK_REACH 4
#define WORDMARK_LIP_ALPHA 0x5cu

// wordmark.js: the height a row saves at the tip and the share of a side that runs straight. And in the frame's words,
// the share of the flight the funnel forms over and the share past which the name starts up, .8 of that
#define WORDMARK_TIP_ROW 0.25f
#define WORDMARK_STRAIGHT 0.35f
#define WORDMARK_FORMS 22938
#define WORDMARK_STARTS 18350

// the straight cuts of TABVLA as incised.js positions them. Each runs from where the stylus goes in to where it lifts,
// on the own units of the word. The cuts are T, A, the stem of B, V, L and A
static const float s_cuts[][4] = {
    {0.0f, 0.0f, 8.0f, 0.0f},    {4.0f, 0.0f, 4.0f, 10.0f},    {15.1f, 0.0f, 10.6f, 10.0f}, {15.1f, 0.0f, 19.6f, 10.0f},
    {12.8f, 6.6f, 17.4f, 6.6f},  {22.2f, 0.0f, 22.2f, 10.0f},  {31.9f, 0.0f, 36.4f, 10.0f}, {40.9f, 0.0f, 36.4f, 10.0f},
    {43.5f, 0.0f, 43.5f, 10.0f}, {43.5f, 10.0f, 50.0f, 10.0f}, {57.1f, 0.0f, 52.6f, 10.0f}, {57.1f, 0.0f, 61.6f, 10.0f},
    {54.8f, 6.6f, 59.4f, 6.6f},
};
// B's two bowls: the stem's x and where the bowl leaves it, the arc's center and radius, and where it comes back
static const float s_bowls[][6] = {
    {22.2f, 0.0f, 26.2f, 2.4f, 2.4f, 4.8f},
    {22.2f, 4.8f, 26.7f, 7.4f, 2.6f, 10.0f},
};

// the stages of the flight, and of the fade in, slide and fade out of TABVLA, one for the time of a frame. Then the
// opacity of TABVLA at each, and its share of the way up. Tables made once hold its curves: ease-in-out as it fades in,
// ease-out as it slides, and ease-in as it fades out
#define WORDMARK_FLIGHT_STAGES ((unsigned int)(WORDMARK_FLIGHT_MS / WORDMARK_FRAME_MS) + 1u)
#define WORDMARK_SHOW_STAGES ((unsigned int)(WORDMARK_FADE_IN_MS / WORDMARK_FRAME_MS) + 1u)
#define WORDMARK_SLIDE_STAGES ((unsigned int)(WORDMARK_SLIDE_MS / WORDMARK_FRAME_MS) + 1u)
#define WORDMARK_FADE_STAGES ((unsigned int)(WORDMARK_FADE_OUT_MS / WORDMARK_FRAME_MS) + 1u)
static unsigned char s_shows[WORDMARK_SHOW_STAGES];
static int s_slides[WORDMARK_SLIDE_STAGES];
static unsigned char s_fades[WORDMARK_FADE_STAGES];
static int s_curves_created;

// the wordmark, as the program has one
static Wordmark s_wordmark;

// The colors that the wordmark adds to the palette, in the order of WORDMARK_COLOR_*. The large name is on the rung
// of 86 of the ladder, and the lip of the cuts takes it. The cuts are `--deep` at 80% with black, and their OKLCH
// lightness by 1.15
static const TokenColor s_wordmark_colors[WORDMARK_COLORS] = {
    {"wordmark.foreground", FORMATS_RGB(0xd7u, 0xd6u, 0xdfu)},
    {"wordmark.incised", FORMATS_RGB(0x11u, 0x10u, 0x2bu)},
};

void wordmark_colors(const WordmarkStillCfg *args)
{
    (void)args;
    EMBED_CALL(palette_program.colors, PaletteProgramCfg, .colors = s_wordmark_colors, .count = WORDMARK_COLORS);
}

static void wordmark_curves_init(void)
{
    if (s_curves_created)
    {
        return;
    }
    int curve[EASE_STEPS + 1u];
    EMBED_CALL(autohide_table.ease_table_init, AutohideTableCfg, .table = curve, .x1 = 0.42, .y1 = 0.0, .x2 = 0.58,
               .y2 = 1.0);
    for (unsigned int stage = 0u; stage < WORDMARK_SHOW_STAGES; stage += 1u)
    {
        // a share of a time under a second is a word, and a share of 255, rounded, is a byte
        const int part = (int)(((unsigned long long)stage * WORDMARK_FRAME_MS * FIXED_ONE) / WORDMARK_FADE_IN_MS);
        s_shows[stage] = (unsigned char)(((EMBED_CALL(autohide_share.ease_table_read, AutohideShareCfg,
                                                      .table_read = curve, .share = part) *
                                           255) +
                                          (FIXED_ONE / 2)) >>
                                         16);
    }
    EMBED_CALL(autohide_table.ease_table_init, AutohideTableCfg, .table = curve, .x1 = 0.0, .y1 = 0.0, .x2 = 0.58,
               .y2 = 1.0);
    for (unsigned int stage = 0u; stage < WORDMARK_SLIDE_STAGES; stage += 1u)
    {
        // a share of a time under a second is a word
        s_slides[stage] =
            EMBED_CALL(autohide_share.ease_table_read, AutohideShareCfg, .table_read = curve,
                       .share = (int)(((unsigned long long)stage * WORDMARK_FRAME_MS * FIXED_ONE) / WORDMARK_SLIDE_MS));
    }
    EMBED_CALL(autohide_table.ease_table_init, AutohideTableCfg, .table = curve, .x1 = 0.42, .y1 = 0.0, .x2 = 1.0,
               .y2 = 1.0);
    for (unsigned int stage = 0u; stage < WORDMARK_FADE_STAGES; stage += 1u)
    {
        // a share of a time under a second is a word, and a share of 255, rounded, is a byte
        const int part = (int)(((unsigned long long)stage * WORDMARK_FRAME_MS * FIXED_ONE) / WORDMARK_FADE_OUT_MS);
        s_fades[stage] = (unsigned char)((((FIXED_ONE - EMBED_CALL(autohide_share.ease_table_read, AutohideShareCfg,
                                                                   .table_read = curve, .share = part)) *
                                           255) +
                                          (FIXED_ONE / 2)) >>
                                         16);
    }
    s_curves_created = 1;
}

void wordmark_init(const WordmarkStillCfg *args)
{
    (void)args;
    memor.set(&(MemoriaCfg){.dst = &s_wordmark, .val = 0, .bytes = EMBED_SIZEOF(s_wordmark)});
}

typedef struct
{
    float pixels;
    const WindowFrame *frame;
    unsigned int em;
    WordmarkPosition *position_out;
    const WordmarkPosition *place;
    float *cover;
    unsigned int width;
    unsigned int height;
    const float *point;
    unsigned int count;
    float unit;
    float pad;
    unsigned char *cover_bytes;
    unsigned char *other;
    unsigned int passes;
    const Palette *palette;
    int share;
    int footer;
    int *read_at;
    int *side_share;
    unsigned int raster_width;
    const int *read_at_read;
    const int *side_share_read;
    int part;
    WordmarkSpan *span;
    Color *color_out;
    unsigned char *work;
    unsigned int plane;
    unsigned int *spans;
    unsigned int *colors;
    unsigned int stage;
    Raster *raster;
    Color color;
    unsigned long long through;
    int from_row;
    int to_row;
    int first_fixed;
    int last_fixed;
    unsigned int from_x;
    unsigned int end_x;
    unsigned int *from_pointer;
    unsigned int *end_pointer;
} WordmarkCtx;

void wordmark_end(const WordmarkStillCfg *args)
{
    (void)args;
    s_wordmark.flight_first = EMBED_NULL;
    s_wordmark.flight_span = EMBED_NULL;
    s_wordmark.flight_color = EMBED_NULL;
    s_wordmark.row_sum = EMBED_NULL;
    s_wordmark.text_color = EMBED_NULL;
    s_wordmark.row = EMBED_NULL;
    s_wordmark.name.pixels = EMBED_NULL;
    s_wordmark.under.pixels = EMBED_NULL;
    s_wordmark.under.width = 0u;
    s_wordmark.under.height = 0u;
    s_wordmark.bar = (Raster){0};
    s_wordmark.created_em = 0u;
    s_wordmark.positioned_width = 0u;
}

const Wordmark *wordmark_state(const WordmarkStillCfg *args)
{
    (void)args;
    return &s_wordmark;
}

void wordmark_still(const WordmarkStillCfg *args)
{
    int still = args->still;
    s_wordmark.still = still;
    if (!still)
    {
        return;
    }
    s_wordmark.fade_in_finished = 1;
    if (s_wordmark.exit_start_ms != 0ULL)
    {
        s_wordmark.exit_start_ms = 0ULL;
        s_wordmark.pours = 0;
        s_wordmark.home = 1;
        s_wordmark.flight_first = EMBED_NULL;
        s_wordmark.flight_span = EMBED_NULL;
        s_wordmark.flight_color = EMBED_NULL;
        s_wordmark.row_sum = EMBED_NULL;
        s_wordmark.text_color = EMBED_NULL;
        s_wordmark.row = EMBED_NULL;
        s_wordmark.name.pixels = EMBED_NULL;
        s_wordmark.under.pixels = EMBED_NULL;
        s_wordmark.under.width = 0u;
        s_wordmark.under.height = 0u;
        s_wordmark.created_em = 0u;
        s_wordmark.positioned_width = 0u;
    }
}

void wordmark_are(const WordmarkFrameCfg *args)
{
    const unsigned long long now_ms = args->now_ms;
    s_wordmark.exists = 1;
    s_wordmark.displayed = 0;
    s_wordmark.visible_start_ms = now_ms;
    s_wordmark.fade_in_finished = s_wordmark.still;
}

void wordmark_displayed(const WordmarkFrameCfg *args)
{
    if (s_wordmark.exists && !s_wordmark.displayed)
    {
        s_wordmark.displayed = 1;
        s_wordmark.visible_start_ms = args->now_ms;
    }
}

void wordmark_land(const WordmarkStillCfg *args)
{
    (void)args;
    s_wordmark.home = 1;
}

void wordmark_tree_read(const WordmarkStillCfg *args)
{
    (void)args;
    s_wordmark.tree_read = 1;
}

// a size in pixels rounded to a whole pixel; every place here is far inside what an int represents
EMBED_INLINE int wordmark_round(const WordmarkCtx *args)
{
    return (int)arith_round_f32(args->pixels);
}

// the name's em for the frame
EMBED_INLINE unsigned int wordmark_em(const WordmarkCtx *args)
{
    // the window's width and the scale are far inside what an int represents
    const int required = (WORDMARK_EM_SHARE * (int)args->frame->width) / 100;
    const int min =
        EMBED_CALL(window_frame_pixels.scale, FramePixelsCfg, .pixels = WORDMARK_EM_MIN, .scale = args->frame->scale);
    const int max =
        EMBED_CALL(window_frame_pixels.scale, FramePixelsCfg, .pixels = WORDMARK_EM_MAX, .scale = args->frame->scale);
    // the em is within its clamp, which is not negative
    const int bounded = (required > max) ? max : required;
    return (unsigned int)((required < min) ? min : bounded);
}

// the name's place on the frame's inside at `em`
EMBED_INLINE void wordmark_position_get(const WordmarkCtx *args)
{
    args->position_out->em = args->em;
    const float size = (float)args->em;
    const float side = WORDMARK_ICON * size;
    const float middle = (float)args->frame->inside.x + ((float)args->frame->inside.width / 2.0f);
    const float top =
        (float)args->frame->inside.y + (((float)args->frame->inside.height - (WORDMARK_COLUMN * size)) / 2.0f);
    args->position_out->name = (Rect){EMBED_CALL(wordmark_round, WordmarkCtx, .pixels = middle - (side / 2.0f)),
                                      EMBED_CALL(wordmark_round, WordmarkCtx, .pixels = top),
                                      EMBED_CALL(wordmark_round, WordmarkCtx, .pixels = side),
                                      EMBED_CALL(wordmark_round, WordmarkCtx, .pixels = side)};
    const float under_height = WORDMARK_UNDER_TALL * size;
    const float under_width = under_height * WORDMARK_BOX_WIDE / WORDMARK_BOX_TALL;
    args->position_out->under = (Rect){
        EMBED_CALL(wordmark_round, WordmarkCtx, .pixels = middle - (under_width / 2.0f)),
        args->position_out->name.y + EMBED_CALL(wordmark_round, WordmarkCtx, .pixels = side + (WORDMARK_GAP * size)),
        EMBED_CALL(wordmark_round, WordmarkCtx, .pixels = under_width),
        EMBED_CALL(wordmark_round, WordmarkCtx, .pixels = under_height)};
    args->position_out->rise = -EMBED_CALL(wordmark_round, WordmarkCtx, .pixels = WORDMARK_RISE * size);
}

void wordmark_position(const WordmarkGlyphsCfg *args)
{
    EMBED_CALL(wordmark_position_get, WordmarkCtx, .frame = args->frame,
               .em = EMBED_CALL(wordmark_em, WordmarkCtx, .frame = args->frame), .position_out = args->place);
}

// The icon drawn at the em of the place, and its planes. The row of the funnel, its sums and the ends of each row share
// its one cell. The result is 1, or 0 where the call cannot take the cell or the draw of the icon fails
EMBED_INLINE int wordmark_name_init(const WordmarkCtx *args)
{
    // the box of the icon is a square, and its side is not negative
    const unsigned int width = (unsigned int)args->place->name.width;
    const unsigned int height = (unsigned int)args->place->name.height;
    const unsigned long long pixels = (unsigned long long)width * height;
    const unsigned long long picture = pixels * EMBED_SIZEOF(Color);
    const unsigned long long sums = (unsigned long long)width * EMBED_SIZEOF(*s_wordmark.row_sum);
    const unsigned long long ends = (unsigned long long)height * EMBED_SIZEOF(*s_wordmark.text_color);
    const unsigned long long rows = (unsigned long long)width * WORDMARK_PLANES;
    // the picture, the sums, the ends, the row and the planes lie in the wordmark's name part of the block
    unsigned char *const cell = EMBED_CALL(block_part.span, BlockPartCfg, .part = BLOCK_WORDMARK_NAME,
                                           .bytes = picture + sums + ends + rows + (pixels * WORDMARK_PLANES));
    if ((cell == EMBED_NULL) ||
        !EMBED_CALL(gui_program_icon.glass, ProgramIconCfg, .pixels = (Color *)(void *)cell, .size = width))
    {
        return 0;
    }
    s_wordmark.name = (Raster){.width = width, .height = height, .pixels = (Color *)(void *)cell};
    s_wordmark.row_sum = (unsigned int *)(void *)(cell + picture);
    s_wordmark.text_color = (unsigned short (*)[2])(void *)(cell + picture + sums);
    s_wordmark.row = cell + picture + sums + ends;
    s_wordmark.plane = s_wordmark.row + rows;
    for (unsigned long long at = 0ULL; at < pixels; at += 1ULL)
    {
        const Color color = s_wordmark.name.pixels[at];
        const unsigned int alpha = ALPHA_OF(color);
        for (unsigned int plane = 0u; plane < WORDMARK_PLANE_ALPHA; plane += 1u)
        {
            // a byte by a share of 255, rounded, is a byte
            s_wordmark.plane[(plane * pixels) + at] =
                (unsigned char)(((((color >> (8u * plane)) & 0xffu) * alpha) + 127u) / 255u);
        }
        s_wordmark.plane[(WORDMARK_PLANE_ALPHA * pixels) + at] = (unsigned char)alpha;
    }
    const unsigned char *const alphas = s_wordmark.plane + (WORDMARK_PLANE_ALPHA * pixels);
    // each row's first column that is not clear and the column past its last: a frame's work is what lies between
    for (unsigned int row = 0u; row < height; row += 1u)
    {
        const unsigned char *const cover = &alphas[(unsigned long long)row * width];
        // a row's width is far inside what an unsigned int counts
        const unsigned int first =
            (unsigned int)EMBED_CALL(memor.run, MemoriaCfg, .src = cover, .bytes = width, .val = 0u);
        const unsigned int inner_end =
            width - (unsigned int)EMBED_CALL(memor.run_last, MemoriaCfg, .src = cover + first, .bytes = width - first,
                                             .val = 0u);
        // a column of the mask is below 2^16
        s_wordmark.text_color[row][0] = (unsigned short)first;
        s_wordmark.text_color[row][1] = (unsigned short)inner_end;
    }
    return 1;
}

// the cut along `count` of `point`, x and y on the units of the word, filled on `cover`. One side runs from head to
// tail, and the other runs back. Its half width falls from the width of the head to that of the tail as the stylus
// lifts. `unit` is the pixels of a unit, and `pad` is how far in the box of the word is from the corner of the cover
static void wordmark_cut_fill(const WordmarkCtx *args)
{
    if (args->count < 2u)
    {
        return;
    }
    float *cover = args->cover;
    unsigned int width = args->width;
    unsigned int height = args->height;
    float reached[WORDMARK_CUT_POINTS];
    reached[0] = 0.0f;
    for (unsigned int at = 1u; at < args->count; at += 1u)
    {
        const float across = args->point[at * 2u] - args->point[(at - 1u) * 2u];
        const float down = args->point[(at * 2u) + 1u] - args->point[((at - 1u) * 2u) + 1u];
        reached[at] = reached[at - 1u] + arith_root_f32((across * across) + (down * down));
    }
    const float length = reached[args->count - 1u];
    // a length in units, doubled and rounded up, is a small count
    const unsigned int required = (unsigned int)arith_ceil_f32(length * 2.0f);
    const unsigned int min = (required < 8u) ? 8u : required;
    const unsigned int steps = (min > WORDMARK_CUT_STEPS) ? WORDMARK_CUT_STEPS : min;
    const unsigned int corners = 2u * (steps + 1u);
    float corner[(WORDMARK_CUT_STEPS + 1u) * 4u];
    unsigned int segment = 0u;
    for (unsigned int step = 0u; step <= steps; step += 1u)
    {
        const float along = (length * (float)step) / (float)steps;
        while ((segment + 2u < args->count) && (reached[segment + 1u] < along))
        {
            segment += 1u;
        }
        const float from_x = args->point[segment * 2u];
        const float from_y = args->point[(segment * 2u) + 1u];
        const float to_x = args->point[(segment + 1u) * 2u];
        const float to_y = args->point[((segment + 1u) * 2u) + 1u];
        const float span = reached[segment + 1u] - reached[segment];
        const float share = (along - reached[segment]) / span;
        const float x = from_x + ((to_x - from_x) * share);
        const float y = from_y + ((to_y - from_y) * share);
        const float lifted = 1.0f - ((float)step / (float)steps);
        const float half = WORDMARK_CUT_TAIL + ((WORDMARK_CUT_HEAD - WORDMARK_CUT_TAIL) * lifted * lifted);
        const float normal_x = (-(to_y - from_y) / span) * half;
        const float normal_y = ((to_x - from_x) / span) * half;
        const unsigned int back = corners - 1u - step;
        corner[step * 2u] = ((x + normal_x + WORDMARK_BOX_EDGE) * args->unit) + args->pad;
        corner[(step * 2u) + 1u] = ((y + normal_y + WORDMARK_BOX_EDGE) * args->unit) + args->pad;
        corner[back * 2u] = ((x - normal_x + WORDMARK_BOX_EDGE) * args->unit) + args->pad;
        corner[(back * 2u) + 1u] = ((y - normal_y + WORDMARK_BOX_EDGE) * args->unit) + args->pad;
    }
    EMBED_CALL(icons_cover.polygon_fill, IconsCoverCfg, .cover = cover, .width = width, .height = height,
               .corner = corner, .corners = corners);
}

// every cut of TABVLA filled on `cover`
EMBED_INLINE void wordmark_word_cut(const WordmarkCtx *args)
{
    for (unsigned int at = 0u; at < EMBED_SIZEOF(s_cuts) / EMBED_SIZEOF(s_cuts[0]); at += 1u)
    {
        EMBED_CALL(wordmark_cut_fill, WordmarkCtx, .cover = args->cover, .width = args->width, .height = args->height,
                   .point = s_cuts[at], .count = 2u, .unit = args->unit, .pad = args->pad);
    }
    for (unsigned int at = 0u; at < EMBED_SIZEOF(s_bowls) / EMBED_SIZEOF(s_bowls[0]); at += 1u)
    {
        const float *const bowl = s_bowls[at];
        float point[WORDMARK_CUT_POINTS * 2u];
        point[0] = bowl[0];
        point[1] = bowl[1];
        // the arc from straight up round the right to straight down, on the page's twelve steps
        for (unsigned int step = 0u; step < WORDMARK_ARC_POINTS; step += 1u)
        {
            const float angle = (3.14159265f * (float)step) / (float)(WORDMARK_ARC_POINTS - 1u);
            point[(step + 1u) * 2u] = bowl[2] + (bowl[4] * arith_sin_f32(angle));
            point[((step + 1u) * 2u) + 1u] = bowl[3] - (bowl[4] * arith_cos_f32(angle));
        }
        point[(WORDMARK_ARC_POINTS + 1u) * 2u] = bowl[0];
        point[((WORDMARK_ARC_POINTS + 1u) * 2u) + 1u] = bowl[5];
        EMBED_CALL(wordmark_cut_fill, WordmarkCtx, .cover = args->cover, .width = args->width, .height = args->height,
                   .point = point, .count = WORDMARK_ARC_POINTS + 2u, .unit = args->unit, .pad = args->pad);
    }
}

// `cover` blurred by `passes` of a one, two, one kernel across and down. `other` is a cover of the same size to work
// in. Each pass adds half the square of a pixel to the variance of the blur
EMBED_INLINE void wordmark_blur(const WordmarkCtx *args)
{
    for (unsigned int pass = 0u; pass < args->passes; pass += 1u)
    {
        for (unsigned int y = 0u; y < args->height; y += 1u)
        {
            const unsigned char *const row = &args->cover_bytes[y * args->width];
            for (unsigned int x = 0u; x < args->width; x += 1u)
            {
                const unsigned int before = row[(x > 0u) ? x - 1u : x];
                const unsigned int after = row[(x + 1u < args->width) ? x + 1u : x];
                // the kernel's weights are four: a mean of bytes, rounded, is a byte
                args->other[(y * args->width) + x] = (unsigned char)((before + (2u * row[x]) + after + 2u) >> 2u);
            }
        }
        for (unsigned int y = 0u; y < args->height; y += 1u)
        {
            const unsigned char *const above = &args->other[((y > 0u) ? y - 1u : y) * args->width];
            const unsigned char *const row = &args->other[y * args->width];
            const unsigned char *const below = &args->other[((y + 1u < args->height) ? y + 1u : y) * args->width];
            for (unsigned int x = 0u; x < args->width; x += 1u)
            {
                args->cover_bytes[(y * args->width) + x] =
                    (unsigned char)((above[x] + (2u * row[x]) + below[x] + 2u) >> 2u);
            }
        }
    }
}

// the picture of TABVLA, made at the em of the place. At the bottom is the shade, --lifted, of the cuts and their lip
// together. The shade has a blur of one pixel of the page, and sits one pixel of the page up.
// Over it is the lip, --open-fg at 36%, one pixel of the page down. The cuts go over both. The result is 1, or 0 where
// the call cannot take a cell
EMBED_INLINE int wordmark_under_init(const WordmarkCtx *args)
{
    // the lip's drop, a page's pixel at the scale, at least one
    const int scaled_one =
        EMBED_CALL(window_frame_pixels.scale, FramePixelsCfg, .pixels = 1, .scale = args->frame->scale);
    const int bevel_drop = (scaled_one < 1) ? 1 : scaled_one;
    const int reach =
        EMBED_CALL(window_frame_pixels.scale, FramePixelsCfg, .pixels = WORDMARK_REACH, .scale = args->frame->scale);
    // the box's sides and the reach are not negative
    const unsigned int width = (unsigned int)(args->place->under.width + (2 * reach));
    const unsigned int height = (unsigned int)(args->place->under.height + (2 * reach));
    const unsigned long long pixels = (unsigned long long)width * height;
    // the cut's coverage floats and its three byte planes lie in the wordmark's work part of the block
    float *const floats = (float *)(void *)EMBED_CALL(block_part.span, BlockPartCfg, .part = BLOCK_WORDMARK_WORK,
                                                      .bytes = (pixels * EMBED_SIZEOF(*floats)) + (3ULL * pixels));
    if ((floats == EMBED_NULL) || !EMBED_CALL(block_raster.init, BlockRasterCfg, .raster = &s_wordmark.under,
                                              .width = width, .height = height, .part = BLOCK_WORDMARK_UNDER))
    {
        return 0;
    }
    memor.set(&(MemoriaCfg){.dst = floats, .val = 0, .bytes = pixels * EMBED_SIZEOF(*floats)});
    const float unit = (WORDMARK_UNDER_TALL * (float)args->place->em) / WORDMARK_BOX_TALL;
    EMBED_CALL(wordmark_word_cut, WordmarkCtx, .cover = floats, .width = width, .height = height, .unit = unit,
               .pad = (float)reach);
    unsigned char *const cuts = (unsigned char *)(floats + pixels);
    unsigned char *const shade = cuts + pixels;
    unsigned char *const other = shade + pixels;
    for (unsigned long long at = 0ULL; at < pixels; at += 1ULL)
    {
        // a coverage from 0 to 1 by 255, rounded, is a byte
        cuts[at] = (unsigned char)((floats[at] * 255.0f) + 0.5f);
    }
    // the drop is positive
    const unsigned int drop = (unsigned int)bevel_drop;
    for (unsigned int y = 0u; y < height; y += 1u)
    {
        for (unsigned int x = 0u; x < width; x += 1u)
        {
            const unsigned int cut = cuts[(y * width) + x];
            const unsigned int bevel =
                (y >= drop) ? ((cuts[((y - drop) * width) + x] * WORDMARK_LIP_ALPHA) + 127u) / 255u : 0u;
            // two alphas positioned over each other are an alpha
            shade[(y * width) + x] = (unsigned char)(cut + (((bevel * (255u - cut)) + 127u) / 255u));
        }
    }
    EMBED_CALL(wordmark_blur, WordmarkCtx, .cover_bytes = shade, .other = other, .width = width, .height = height,
               .passes = 2u * drop * drop);
    const RasterMask cuts_mask = {width, height, 0, 0, cuts};
    const RasterMask shade_mask = {width, height, 0, 0, shade};
    EMBED_CALL(raster_xy.stenciled_over, RasterXYCfg, .picture = &s_wordmark.under, .mask_bits = &shade_mask, .x = 0,
               .y = -bevel_drop, .color = args->palette->lifted);
    EMBED_CALL(raster_xy.stenciled_over, RasterXYCfg, .picture = &s_wordmark.under, .mask_bits = &cuts_mask, .x = 0,
               .y = bevel_drop,
               .color =
                   (args->palette->program[WORDMARK_COLOR_NAME] & 0x00ffffffu) | ((Color)WORDMARK_LIP_ALPHA << 24u));
    EMBED_CALL(raster_xy.stenciled_over, RasterXYCfg, .picture = &s_wordmark.under, .mask_bits = &cuts_mask, .x = 0,
               .y = 0, .color = args->palette->program[WORDMARK_COLOR_CUT]);
    return 1;
}

// the pictures of the icon and of TABVLA, made where the frame wants another em. Where the frame moved, the call takes
// their places again. For a frame like the last, the call does nothing. The result is 1, or 0 where the call cannot
// make them
static int wordmark_pictures_init(const WordmarkCtx *args)
{
    const Rect inside = args->frame->inside;
    if ((s_wordmark.positioned_width == args->frame->width) && (s_wordmark.positioned_inside.x == inside.x) &&
        (s_wordmark.positioned_inside.y == inside.y) && (s_wordmark.positioned_inside.width == inside.width) &&
        (s_wordmark.positioned_inside.height == inside.height))
    {
        return 1;
    }
    const unsigned int em = wordmark_em(args);
    WordmarkPosition place;
    if (s_wordmark.created_em != em)
    {
        s_wordmark.row_sum = EMBED_NULL;
        s_wordmark.text_color = EMBED_NULL;
        s_wordmark.row = EMBED_NULL;
        s_wordmark.name.pixels = EMBED_NULL;
        s_wordmark.under.pixels = EMBED_NULL;
        s_wordmark.under.width = 0u;
        s_wordmark.under.height = 0u;
        s_wordmark.created_em = 0u;
        s_wordmark.positioned_width = 0u;
        EMBED_CALL(wordmark_position_get, WordmarkCtx, .frame = args->frame, .em = em, .position_out = &place);
        if (!EMBED_CALL(wordmark_name_init, WordmarkCtx, .place = &place) ||
            !EMBED_CALL(wordmark_under_init, WordmarkCtx, .palette = args->palette, .frame = args->frame,
                        .place = &place))
        {
            s_wordmark.row_sum = EMBED_NULL;
            s_wordmark.text_color = EMBED_NULL;
            s_wordmark.row = EMBED_NULL;
            s_wordmark.name.pixels = EMBED_NULL;
            s_wordmark.under.pixels = EMBED_NULL;
            s_wordmark.under.width = 0u;
            s_wordmark.under.height = 0u;
            s_wordmark.created_em = 0u;
            s_wordmark.positioned_width = 0u;
            return 0;
        }
        s_wordmark.created_em = em;
    }
    else
    {
        EMBED_CALL(wordmark_position_get, WordmarkCtx, .frame = args->frame, .em = em, .position_out = &place);
    }
    // the sides of the icon are far inside what an int represents
    s_wordmark.from = (Rect){place.name.x, place.name.y, (int)s_wordmark.name.width, (int)s_wordmark.name.height};
    s_wordmark.under_box = place.under;
    const int reach =
        EMBED_CALL(window_frame_pixels.scale, FramePixelsCfg, .pixels = WORDMARK_REACH, .scale = args->frame->scale);
    s_wordmark.under_x = place.under.x - reach;
    s_wordmark.under_y = place.under.y - reach;
    s_wordmark.rise = place.rise;
    s_wordmark.positioned_width = args->frame->width;
    s_wordmark.positioned_inside = inside;
    return 1;
}

// a share of the way, in the frame's words, eased to be still at both ends, as the page's `smooth` does
EMBED_INLINE int wordmark_smooth(const WordmarkCtx *args)
{
    long long part;
    if (args->share < 0)
    {
        part = 0LL;
    }
    else if (args->share > FIXED_ONE)
    {
        part = (long long)FIXED_ONE;
    }
    else
    {
        part = (long long)args->share;
    }
    // the result is between 0 and a whole
    return (int)((((part * part) >> 16) * ((3LL * FIXED_ONE) - (2LL * part))) >> 16);
}

// the tables of the funnel for a name at the place of `wordmark`. They give where each row of the window reads the
// name, and how far it bends, into `read_at` and `side_share`. Each has room for the foot and two
EMBED_INLINE void wordmark_funnel_layout(const WordmarkCtx *args)
{
    const float high = (float)s_wordmark.from.height;
    const float reach = (float)args->footer;
    const float shortens = (((float)args->footer - high) > 1.0f) ? (float)args->footer - high : 1.0f;
    const float offset = shortens * (1.0f - WORDMARK_TIP_ROW) / 2.0f;
    // the foot is positive
    for (unsigned int row = 0u; row < (unsigned int)args->footer + 2u; row += 1u)
    {
        const float y = (float)row;
        float read = y;
        if (y < shortens - offset)
        {
            const float way = arith_root_f32((WORDMARK_TIP_ROW * WORDMARK_TIP_ROW) +
                                             ((2.0f * (1.0f - WORDMARK_TIP_ROW) * y) / shortens));
            read = ((way - WORDMARK_TIP_ROW) * shortens / (1.0f - WORDMARK_TIP_ROW)) - offset;
        }
        const float part = (y + 0.5f) / reach;
        const float clamped = (part > 1.0f) ? 1.0f : part;
        const float sided = (WORDMARK_STRAIGHT * clamped) +
                            ((1.0f - WORDMARK_STRAIGHT) * clamped * clamped * (3.0f - (2.0f * clamped)));
        // a place in rows with sixteen bits of fraction, and a share of a whole, each is a word
        args->read_at[row] = (y < shortens - offset) ? (int)(read * (float)FIXED_ONE) : (int)row * FIXED_ONE;
        args->side_share[row] = (int)((1.0f - sided) * (float)FIXED_ONE);
    }
}

void wordmark_under_at(const WordmarkReadCfg *args)
{
    const unsigned long long now_ms = args->now_ms;
    int *down = args->down;
    unsigned int *opacity = args->opacity;
    *down = 0;
    *opacity = 0u;
    if (s_wordmark.exists)
    {
        const unsigned long long through = now_ms - s_wordmark.visible_start_ms;
        if (s_wordmark.still || (through >= WORDMARK_FADE_IN_DELAY_MS + WORDMARK_FADE_IN_MS))
        {
            *opacity = 255u;
        }
        else if (through > WORDMARK_FADE_IN_DELAY_MS)
        {
            wordmark_curves_init();
            *opacity = s_shows[(through - WORDMARK_FADE_IN_DELAY_MS) / WORDMARK_FRAME_MS];
        }
        return;
    }
    if (s_wordmark.exit_start_ms == 0ULL)
    {
        return;
    }
    const unsigned long long through = now_ms - s_wordmark.exit_start_ms;
    if (through < WORDMARK_SLIDE_MS)
    {
        *down = s_wordmark.under_down[through / WORDMARK_FRAME_MS];
        *opacity = 255u;
        return;
    }
    *down = s_wordmark.rise;
    const unsigned long long fades = WORDMARK_SLIDE_MS + WORDMARK_FADE_OUT_DELAY_MS;
    if (through < fades)
    {
        *opacity = 255u;
    }
    else if (through < fades + WORDMARK_FADE_OUT_MS)
    {
        wordmark_curves_init();
        *opacity = s_fades[(through - fades) / WORDMARK_FRAME_MS];
    }
}

// the icon's whole side in the bar in pixels
EMBED_INLINE int wordmark_bar_logo_side(const WordmarkCtx *args)
{
    return EMBED_CALL(wordmark_round, WordmarkCtx,
                      .pixels = (BAR_MARK_SIDE * (float)args->frame->scale) / (float)SCALE_ONE);
}

// each stage of the flight, made once. The result is 1, or 0 where the call cannot take a cell or the funnel has no
// length
EMBED_INLINE int wordmark_flight_init(const WordmarkCtx *args);

// the stage of the flight located `through` milliseconds on
EMBED_INLINE unsigned int wordmark_stage_at(const WordmarkCtx *args)
{
    const unsigned long long reached = args->through / WORDMARK_FRAME_MS;
    // the stage is one of the stages, far fewer than an int counts
    return (reached >= WORDMARK_FLIGHT_STAGES) ? WORDMARK_FLIGHT_STAGES - 1u : (unsigned int)reached;
}

// Whether the name at `now` is another picture than the last tick owed a frame for. The call then keeps this picture.
// While the icon does not pour, its stage is WORDMARK_FLIGHT_STAGES
EMBED_INLINE int wordmark_picture_changed(const WordmarkFrameCfg *args)
{
    int down = 0;
    unsigned int opacity = 0u;
    EMBED_CALL(wordmark_reads.under_at, WordmarkReadCfg, .now_ms = args->now_ms, .down = &down, .opacity = &opacity);
    const unsigned int stage = s_wordmark.pours ? EMBED_CALL(wordmark_stage_at, WordmarkCtx,
                                                             .through = args->now_ms - s_wordmark.exit_start_ms)
                                                : WORDMARK_FLIGHT_STAGES;
    const int changed =
        (stage != s_wordmark.owed_stage) || (down != s_wordmark.owed_down) || (opacity != s_wordmark.owed_opacity);
    s_wordmark.owed_stage = stage;
    s_wordmark.owed_down = down;
    s_wordmark.owed_opacity = opacity;
    return changed;
}

int wordmark_tick(const WordmarkFrameCfg *args)
{
    const unsigned long long now_ms = args->now_ms;
    if (s_wordmark.exists)
    {
        if (!s_wordmark.displayed)
        {
            return 0;
        }
        const unsigned long long through = now_ms - s_wordmark.visible_start_ms;
        if (s_wordmark.tree_read && (through >= WORDMARK_MIN_VISIBLE_MS))
        {
            // the pane leaves. The view comes back under the name, and the name goes to the foot of the bar under the
            // icon. With less motion on, it is home at once
            s_wordmark.exists = 0;
            if (s_wordmark.still ||
                !EMBED_CALL(wordmark_pictures_init, WordmarkCtx, .palette = args->palette, .frame = args->frame))
            {
                s_wordmark.home = 1;
                s_wordmark.row_sum = EMBED_NULL;
                s_wordmark.text_color = EMBED_NULL;
                s_wordmark.row = EMBED_NULL;
                s_wordmark.name.pixels = EMBED_NULL;
                s_wordmark.under.pixels = EMBED_NULL;
                s_wordmark.under.width = 0u;
                s_wordmark.under.height = 0u;
                s_wordmark.created_em = 0u;
                s_wordmark.positioned_width = 0u;
                return 1;
            }
            const Rect logo = wordmark_frame.logo_square(args);
            const unsigned long long made_from_ms = clock_milliseconds();
            s_wordmark.tip_y = args->frame->top_menu.y + args->frame->top_menu.height;
            s_wordmark.tip_left = logo.x;
            s_wordmark.tip_right = logo.x + EMBED_CALL(wordmark_bar_logo_side, WordmarkCtx, .frame = args->frame);
            wordmark_curves_init();
            for (unsigned int stage = 0u; stage < WORDMARK_SLIDE_STAGES; stage += 1u)
            {
                // a share of the way up, rounded, is far inside what a short represents
                const long long way = (long long)s_slides[stage] * (long long)s_wordmark.rise;
                s_wordmark.under_down[stage] =
                    (short)((way + ((way < 0LL) ? -(FIXED_ONE / 2) : (FIXED_ONE / 2))) / FIXED_ONE);
            }
            // the width of the window is the width of the frame, which the flight cuts to
            s_wordmark.pours = EMBED_CALL(wordmark_flight_init, WordmarkCtx, .raster_width = args->frame->width);
            s_wordmark.home = !s_wordmark.pours;
            if (!s_wordmark.pours)
            {
                s_wordmark.row_sum = EMBED_NULL;
                s_wordmark.text_color = EMBED_NULL;
                s_wordmark.row = EMBED_NULL;
                s_wordmark.name.pixels = EMBED_NULL;
            }
            // The clock of the flight starts after the call made its stages. The large name rests on the screen until
            // then, and the flight loses no stage to that work
            s_wordmark.exit_start_ms = now_ms + (clock_milliseconds() - made_from_ms);
            return 1;
        }
        s_wordmark.fade_in_finished =
            s_wordmark.fade_in_finished || (through >= WORDMARK_FADE_IN_DELAY_MS + WORDMARK_FADE_IN_MS);
        return wordmark_picture_changed(args);
    }
    if (s_wordmark.exit_start_ms == 0ULL)
    {
        return 0;
    }
    const unsigned long long through = now_ms - s_wordmark.exit_start_ms;
    if (s_wordmark.pours && (through >= WORDMARK_FLIGHT_MS))
    {
        s_wordmark.pours = 0;
        s_wordmark.home = 1;
        s_wordmark.flight_first = EMBED_NULL;
        s_wordmark.flight_span = EMBED_NULL;
        s_wordmark.flight_color = EMBED_NULL;
    }
    if (through >= WORDMARK_SLIDE_MS + WORDMARK_FADE_OUT_DELAY_MS + WORDMARK_FADE_OUT_MS)
    {
        s_wordmark.exit_start_ms = 0ULL;
        s_wordmark.row_sum = EMBED_NULL;
        s_wordmark.text_color = EMBED_NULL;
        s_wordmark.row = EMBED_NULL;
        s_wordmark.name.pixels = EMBED_NULL;
        s_wordmark.under.pixels = EMBED_NULL;
        s_wordmark.under.width = 0u;
        s_wordmark.under.height = 0u;
        s_wordmark.created_em = 0u;
        s_wordmark.positioned_width = 0u;
        return 1;
    }
    return wordmark_picture_changed(args);
}

int wordmark_moving(const WordmarkReadCfg *args)
{
    if (s_wordmark.exists)
    {
        return s_wordmark.displayed && !s_wordmark.fade_in_finished &&
               (args->now_ms - s_wordmark.visible_start_ms >= WORDMARK_FADE_IN_DELAY_MS);
    }
    if (s_wordmark.exit_start_ms == 0ULL)
    {
        return 0;
    }
    const unsigned long long through = args->now_ms - s_wordmark.exit_start_ms;
    return s_wordmark.pours || (through < WORDMARK_SLIDE_MS) ||
           (through >= WORDMARK_SLIDE_MS + WORDMARK_FADE_OUT_DELAY_MS);
}

unsigned long long wordmark_next_deadline_ms(const WordmarkReadCfg *args)
{
    const unsigned long long now_ms = args->now_ms;
    if (wordmark_moving(args))
    {
        return now_ms + WORDMARK_FRAME_MS;
    }
    if (s_wordmark.exists)
    {
        if (!s_wordmark.displayed)
        {
            return 0ULL;
        }
        if (!s_wordmark.fade_in_finished)
        {
            return s_wordmark.visible_start_ms + WORDMARK_FADE_IN_DELAY_MS;
        }
        if (!s_wordmark.tree_read)
        {
            return 0ULL;
        }
        return s_wordmark.visible_start_ms + WORDMARK_MIN_VISIBLE_MS;
    }
    // with the icon home, TABVLA rests until its fade out starts
    return (s_wordmark.exit_start_ms != 0ULL)
               ? s_wordmark.exit_start_ms + WORDMARK_SLIDE_MS + WORDMARK_FADE_OUT_DELAY_MS
               : 0ULL;
}

// the extent of the icon across its rows from `from_row` to before `to_row`, widened into `from_pointer` and
// `end_pointer`
EMBED_INLINE void wordmark_rows_ink(const WordmarkCtx *args)
{
    const unsigned short (*const text_color)[2] = (const unsigned short (*)[2])s_wordmark.text_color;
    for (int row = args->from_row; row < args->to_row; row += 1)
    {
        if (text_color[row][0] < text_color[row][1])
        {
            *args->from_pointer = (text_color[row][0] < *args->from_pointer) ? text_color[row][0] : *args->from_pointer;
            *args->end_pointer = (text_color[row][1] > *args->end_pointer) ? text_color[row][1] : *args->end_pointer;
        }
    }
}

// the rows of the icon in the plane `plane` from `from_row` to before `to_row`. They land on one row of the window that
// runs from `first_fixed` to `last_fixed`, in rows with sixteen bits of fraction.
//
// Each blends into the row of the wordmark for that plane by its share. The call clears their sums across their extent
// alone, from `from_x` to before `end_x`. The result is the row of the plane from `from_x`
EMBED_INLINE const unsigned char *wordmark_rows_blend(const WordmarkCtx *args)
{
    Wordmark *const wordmark = &s_wordmark;
    const unsigned short (*const text_color)[2] = (const unsigned short (*)[2])wordmark->text_color;
    const unsigned int width = wordmark->name.width;
    // the planes lie one after the other, each with the pixels of the icon
    const unsigned char *const plane =
        wordmark->plane + ((unsigned long long)args->plane * width * wordmark->name.height);
    unsigned char *const blended = wordmark->row + ((unsigned long long)args->plane * width);
    const int first = args->first_fixed;
    const int last = args->last_fixed;
    memor.set(
        &(MemoriaCfg){.dst = wordmark->row_sum + args->from_x,
                      .val = 0,
                      .bytes = (unsigned long long)(args->end_x - args->from_x) * EMBED_SIZEOF(*wordmark->row_sum)});
    const long long full_span = (long long)last - (long long)first;
    for (int row = args->from_row; row < args->to_row; row += 1)
    {
        const int row_start = row * FIXED_ONE;
        const int start = (first > row_start) ? first : row_start;
        const int stop = (last < row_start + FIXED_ONE) ? last : row_start + FIXED_ONE;
        // a share of a row by sixteen bits of fraction is a small word
        const unsigned int weight =
            (unsigned int)((((long long)(stop - start) * FIXED_ONE) + (full_span / 2LL)) / full_span);
        const unsigned char *const row_cover = &plane[(unsigned int)row * width];
        for (unsigned int x = text_color[row][0]; x < text_color[row][1]; x += 1u)
        {
            wordmark->row_sum[x] += row_cover[x] * weight;
        }
    }
    for (unsigned int x = args->from_x; x < args->end_x; x += 1u)
    {
        const unsigned int mean = (wordmark->row_sum[x] + (FIXED_ONE / 2u)) >> 16u;
        // a mean of bytes, 255 at max, is a byte
        blended[x] = (unsigned char)((mean > 255u) ? 255u : mean);
    }
    return blended + args->from_x;
}

// `count` pixels of the four planes at `work`, each plane `raster_width` bytes after the last, made straight colors at
// `color_out`. A pixel with no alpha is clear
EMBED_INLINE void wordmark_planes_join(const WordmarkCtx *args)
{
    for (unsigned int at = 0u; at < args->count; at += 1u)
    {
        const unsigned int alpha = args->work[((unsigned long long)WORDMARK_PLANE_ALPHA * args->raster_width) + at];
        Color color = (Color)alpha << 24u;
        for (unsigned int plane = 0u; (alpha != 0u) && (plane < WORDMARK_PLANE_ALPHA); plane += 1u)
        {
            const unsigned int share = args->work[((unsigned long long)plane * args->raster_width) + at];
            const unsigned int straight = ((share * 255u) + (alpha / 2u)) / alpha;
            color |= ((straight > 255u) ? 255u : straight) << (8u * plane);
        }
        args->color_out[at] = color;
    }
}

// a walk of a stage of the flight at `part`, a share of it in the words of the frame. Each row of the window from the
// tip down takes what the tables say of the icon.
//
// Where a row of the window is a row of the icon, it takes one row of the icon. Where rows get shorter, it takes the
// rows that land on it by their shares. It takes only the parts that are not clear, stretched between the sides of the
// funnel.
//
// With `span` EMBED_NULL, the call only counts the spans and the colors. Else it writes each at `span` and `color_out`,
// through `work`, which has a row of the window for each plane. The spans and the colors come back through `spans` and
// `colors`, added to what they hold
static void wordmark_stage_walk(const WordmarkCtx *args)
{
    unsigned int raster_width = args->raster_width;
    unsigned int *spans = args->spans;
    unsigned int *colors = args->colors;
    const long long forming =
        EMBED_CALL(wordmark_smooth, WordmarkCtx, .share = (int)(((long long)args->part * FIXED_ONE) / WORDMARK_FORMS));
    const long long rising =
        (args->part > WORDMARK_STARTS)
            ? (((long long)(args->part - WORDMARK_STARTS) * FIXED_ONE) / (FIXED_ONE - WORDMARK_STARTS))
            : 0LL;
    const int left = s_wordmark.from.x;
    const int right = s_wordmark.from.x + s_wordmark.from.width;
    const int high = s_wordmark.from.height;
    const int footer = s_wordmark.from.y + s_wordmark.from.height - s_wordmark.tip_y;
    // the name's top row's place at this moment, in rows with sixteen bits of fraction, is far inside what an int
    // represents
    const int top_row = ((footer - high) * FIXED_ONE) - (int)(((rising * rising) >> 16) * (long long)(footer + high));
    const int high_words = high * FIXED_ONE;
    const unsigned int width = s_wordmark.name.width;
    const unsigned short (*const text_color)[2] = (const unsigned short (*)[2])s_wordmark.text_color;
    for (int y = 0; y <= footer; y += 1)
    {
        const int first = args->read_at_read[y] - top_row;
        if (first >= high_words)
        {
            break;
        }
        const int last = args->read_at_read[y + 1] - top_row;
        if (last <= 0)
        {
            continue;
        }
        unsigned int from_x = 0u;
        unsigned int end_x = 0u;
        const int one_row = last - first <= FIXED_ONE;
        const int nearest = (first + (FIXED_ONE / 2)) >> 16;
        const int from_row = (first > 0) ? first >> 16 : 0;
        const int rows_end = (last + (FIXED_ONE - 1)) >> 16;
        const int to_row = (rows_end < high) ? rows_end : high;
        if (one_row)
        {
            // a row of the window is a row of the icon: the one nearest, moved by whole rows
            if ((nearest < 0) || (nearest >= high))
            {
                continue;
            }
            from_x = text_color[nearest][0];
            end_x = text_color[nearest][1];
        }
        else
        {
            // the rows that land on it: the extent of the icon across them
            from_x = width;
            EMBED_CALL(wordmark_rows_ink, WordmarkCtx, .from_row = from_row, .to_row = to_row, .from_pointer = &from_x,
                       .end_pointer = &end_x);
        }
        if (from_x >= end_x)
        {
            continue;
        }
        const long long bend = (forming * (long long)args->side_share_read[y]) >> 16;
        // the sides' places by sixteen bits of fraction are words: a window is far narrower than their range
        const long long start = ((long long)left * FIXED_ONE) + ((long long)(s_wordmark.tip_left - left) * bend);
        const long long end = ((long long)right * FIXED_ONE) + ((long long)(s_wordmark.tip_right - right) * bend);
        const long long across = end - start;
        const int row_left = (int)(start + ((across * from_x) / width));
        const int row_right = (int)(start + ((across * end_x) / width));
        int x = 0;
        // the count of the pixels of the row, which each plane then fills
        const unsigned int count = EMBED_CALL(
            frame_buffer_raster_width.row_cover, RasterWidthCfg, .cover = s_wordmark.row, .width = end_x - from_x,
            .left = row_left, .right = row_right, .raster_width = raster_width, .out = EMBED_NULL, .x_pointer = &x);
        if (count == 0u)
        {
            continue;
        }
        if (args->span != EMBED_NULL)
        {
            for (unsigned int plane = 0u; plane < WORDMARK_PLANES; plane += 1u)
            {
                // the row and the column lie inside the plane
                const unsigned char *const cover =
                    one_row ? &s_wordmark
                                   .plane[((((unsigned long long)plane * (unsigned int)high) + (unsigned int)nearest) *
                                           width) +
                                          from_x]
                            : EMBED_CALL(wordmark_rows_blend, WordmarkCtx, .from_row = from_row, .to_row = to_row,
                                         .first_fixed = first, .last_fixed = last, .from_x = from_x, .end_x = end_x,
                                         .plane = plane);
                (void)EMBED_CALL(frame_buffer_raster_width.row_cover, RasterWidthCfg, .cover = cover,
                                 .width = end_x - from_x, .left = row_left, .right = row_right,
                                 .raster_width = raster_width,
                                 .out = args->work + ((unsigned long long)plane * raster_width), .x_pointer = &x);
            }
            EMBED_CALL(wordmark_planes_join, WordmarkCtx, .work = args->work, .raster_width = raster_width,
                       .count = count, .color_out = args->color_out + *colors);
            // the row's place: the tip's row and how far down the funnel
            args->span[*spans] = (WordmarkSpan){s_wordmark.tip_y + y, x, count, *colors};
        }
        *spans += 1u;
        *colors += count;
    }
}

// a stage's share of the flight in the frame's words
EMBED_INLINE int wordmark_stage_part(const WordmarkCtx *args)
{
    const unsigned long long through = (unsigned long long)args->stage * WORDMARK_FRAME_MS;
    // a share of a time under a second is a word
    return (through >= WORDMARK_FLIGHT_MS) ? FIXED_ONE : (int)((through * FIXED_ONE) / WORDMARK_FLIGHT_MS);
}

// each stage of the flight, made once from the tables of the funnel, which last for this call. One walk sizes the
// stages, and a second walk writes them into one cell. The picture of the icon goes back after them. The result is 1,
// or 0 where the call cannot take a cell or the funnel has no length
EMBED_INLINE int wordmark_flight_init(const WordmarkCtx *args)
{
    const int footer = s_wordmark.from.y + s_wordmark.from.height - s_wordmark.tip_y;
    if (footer < 1)
    {
        return 0;
    }
    // the foot is positive
    const unsigned int entries = (unsigned int)footer + 2u;
    // the two tables of the funnel lie in the work part of the wordmark in the block while the call positions the
    // flight. A row of the window for each plane comes after them
    const unsigned long long tables_bytes = (unsigned long long)entries * 2ULL * EMBED_SIZEOF(int);
    int *const tables =
        (int *)(void *)EMBED_CALL(block_part.span, BlockPartCfg, .part = BLOCK_WORDMARK_WORK,
                                  .bytes = tables_bytes + ((unsigned long long)args->raster_width * WORDMARK_PLANES));
    if (tables == EMBED_NULL)
    {
        return 0;
    }
    int *const read_at = tables;
    int *const side_share = tables + entries;
    EMBED_CALL(wordmark_funnel_layout, WordmarkCtx, .footer = footer, .read_at = read_at, .side_share = side_share);
    unsigned int spans = 0u;
    unsigned int colors = 0u;
    for (unsigned int stage = 0u; stage < WORDMARK_FLIGHT_STAGES; stage += 1u)
    {
        EMBED_CALL(wordmark_stage_walk, WordmarkCtx, .read_at_read = read_at, .side_share_read = side_share,
                   .part = EMBED_CALL(wordmark_stage_part, WordmarkCtx, .stage = stage),
                   .raster_width = args->raster_width, .span = EMBED_NULL, .spans = &spans, .colors = &colors);
    }
    const unsigned long long first_bytes =
        ((unsigned long long)WORDMARK_FLIGHT_STAGES + 1ULL) * EMBED_SIZEOF(unsigned int);
    const unsigned long long span_bytes = (unsigned long long)spans * EMBED_SIZEOF(WordmarkSpan);
    // the flight's stages, spans and colors lie in the wordmark's flight part of the block, across its segments. The
    // spans end at a word, as the colors after them start at one
    unsigned long long cursor = 0ULL;
    unsigned int *const cell = (unsigned int *)(void *)EMBED_CALL(
        block_part.take, BlockPartCfg, .part = BLOCK_WORDMARK_FLIGHT, .cursor = &cursor,
        .bytes = first_bytes + span_bytes + ((unsigned long long)colors * EMBED_SIZEOF(Color)) + 1ULL);
    if (cell == EMBED_NULL)
    {
        return 0;
    }
    s_wordmark.flight_first = cell;
    s_wordmark.flight_span = (WordmarkSpan *)(cell + WORDMARK_FLIGHT_STAGES + 1u);
    s_wordmark.flight_color = (Color *)(void *)((unsigned char *)cell + first_bytes + span_bytes);
    spans = 0u;
    colors = 0u;
    for (unsigned int stage = 0u; stage < WORDMARK_FLIGHT_STAGES; stage += 1u)
    {
        s_wordmark.flight_first[stage] = spans;
        EMBED_CALL(wordmark_stage_walk, WordmarkCtx, .read_at_read = read_at, .side_share_read = side_share,
                   .part = EMBED_CALL(wordmark_stage_part, WordmarkCtx, .stage = stage),
                   .raster_width = args->raster_width, .span = s_wordmark.flight_span,
                   .color_out = s_wordmark.flight_color, .work = (unsigned char *)tables + tables_bytes,
                   .spans = &spans, .colors = &colors);
    }
    s_wordmark.flight_first[WORDMARK_FLIGHT_STAGES] = spans;
    s_wordmark.row_sum = EMBED_NULL;
    s_wordmark.text_color = EMBED_NULL;
    s_wordmark.row = EMBED_NULL;
    s_wordmark.name.pixels = EMBED_NULL;
    return 1;
}

// the stage of the flight located `through` milliseconds on, blitted
EMBED_INLINE void wordmark_stage_layout(const WordmarkCtx *args)
{
    const unsigned int stage = wordmark_stage_at(args);
    for (unsigned int at = s_wordmark.flight_first[stage]; at < s_wordmark.flight_first[stage + 1u]; at += 1u)
    {
        const WordmarkSpan *const span = &s_wordmark.flight_span[at];
        // a span is a picture of one row
        const Raster row = {.width = span->count, .height = 1u, .pixels = s_wordmark.flight_color + span->color};
        EMBED_CALL(raster_x.picture_layout, RasterXCfg, .raster = args->raster, .picture_read = &row, .x = span->x,
                   .y = span->y, .opacity = 255u);
    }
}

void wordmark_draw(const WordmarkFrameCfg *args)
{
    const unsigned long long now_ms = args->now_ms;
    if (!s_wordmark.exists && (s_wordmark.exit_start_ms == 0ULL))
    {
        return;
    }
    if (s_wordmark.exists &&
        !EMBED_CALL(wordmark_pictures_init, WordmarkCtx, .palette = args->palette, .frame = args->frame))
    {
        return;
    }
    int down = 0;
    unsigned int opacity = 0u;
    EMBED_CALL(wordmark_reads.under_at, WordmarkReadCfg, .now_ms = args->now_ms, .down = &down, .opacity = &opacity);
    EMBED_CALL(raster_x.picture_layout, RasterXCfg, .raster = args->raster, .picture_read = &s_wordmark.under,
               .x = s_wordmark.under_x, .y = s_wordmark.under_y + down, .opacity = opacity);
    if (s_wordmark.exists)
    {
        EMBED_CALL(raster_x.picture_layout, RasterXCfg, .raster = args->raster, .picture_read = &s_wordmark.name,
                   .x = s_wordmark.from.x, .y = s_wordmark.from.y, .opacity = 255u);
    }
    else if (s_wordmark.pours)
    {
        EMBED_CALL(wordmark_stage_layout, WordmarkCtx, .raster = args->raster,
                   .through = now_ms - s_wordmark.exit_start_ms);
    }
}

Rect wordmark_logo_square(const WordmarkFrameCfg *args)
{
    return EMBED_CALL(window_bar_mark.rect, BarMarkCfg, .frame = args->frame);
}

void wordmark_logo_draw(const WordmarkFrameCfg *args)
{
    const Rect square = wordmark_logo_square(args);
    if (!s_wordmark.home || EMBED_CALL(glass_raster_rect.rect_empty, RasterRectCfg, .rect = square))
    {
        return;
    }
    // the square's side is positive where it is not empty
    const unsigned int side = (unsigned int)square.width;
    if (s_wordmark.bar.width != side)
    {
        s_wordmark.bar.width = 0u;
        Raster drawn = {0};
        if (!EMBED_CALL(block_raster.init, BlockRasterCfg, .raster = &drawn, .width = side, .height = side,
                        .part = BLOCK_WORDMARK_NAME, .segment = WORDMARK_BAR_SEGMENT) ||
            !EMBED_CALL(gui_program_icon.glass, ProgramIconCfg, .pixels = drawn.pixels, .size = side))
        {
            return;
        }
        s_wordmark.bar = drawn;
    }
    EMBED_CALL(raster_x.picture_layout, RasterXCfg, .raster = args->raster, .picture_read = &s_wordmark.bar,
               .x = square.x, .y = square.y, .opacity = 255u);
}

int wordmark_holds(const WordmarkFrameCfg *args)
{
    if (s_wordmark.exists)
    {
        return EMBED_CALL(glass_raster_rect.rect_holds, RasterRectCfg, .rect = s_wordmark.from, .x = args->x,
                          .y = args->y) ||
               EMBED_CALL(glass_raster_rect.rect_holds, RasterRectCfg, .rect = s_wordmark.under_box, .x = args->x,
                          .y = args->y);
    }
    return s_wordmark.home && EMBED_CALL(glass_raster_rect.rect_holds, RasterRectCfg,
                                         .rect = wordmark_frame.logo_square(args), .x = args->x, .y = args->y);
}

// tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
// SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
// program_icon.c: the draw of the icon of tabvla. The icon has units of its own, 824 to a side from 100 to 924. Each
// part is a shape in those units with a paint, and the parts go one over the other on an opaque ground. The fill of a
// shape gives each pixel the share of it that the shape covers. Last, the cover of the tile is the alpha of the icon.
//
// The glass by itself has a square of its own in the same units, and no ground. Its alpha is the light round the panes
// with the cover of each pane over it. A gap is clear.
//
// A paint is a straight gradient: the colors at equal steps from one point to another, and the opacity at each. The
// tables of this file hold the shapes and the paints of the icon.
#include "program_icon.h"

#include "base/arith/arith.h"
#include "memoria_operor/memoria_operor.h"
#include "window/block.h"
#include "window/icons.h"

// where the tile starts and its side, and the middle of the light round the panes in units
#define ICON_START 100.0f
#define ICON_SIDE 824.0f
#define ICON_LIGHT_REACH 33.0f
// where the square of the glass by itself starts and its side: the panes with a part of the light round them
#define ICON_GLASS_START 232.0f
#define ICON_GLASS_SIDE 560.0f
// the points of half a corner, of a whole corner, of a frame, and of the longest shape, which is a line round a frame
#define ICON_HALF 11u
#define ICON_CORNER ((2u * ICON_HALF) - 1u)
#define ICON_FRAME (4u * ICON_CORNER)
#define ICON_SHAPE ((2u * ICON_FRAME) + 2u)
// the steps of a round corner of a pane
#define ICON_ARC 6u
// the most points of a line along the sides of a pane
#define ICON_LINE ((2u * (ICON_ARC + 1u)) + 2u)

// a point in the units of the icon
typedef struct
{
    float x;
    float y;
} IconPoint;

// A straight gradient. It has where it starts and ends. It has its colors at equal steps between the two, with the
// opacity of each in its alpha, and their count
typedef struct
{
    IconPoint from;
    IconPoint to;
    const Color *color;
    unsigned int colors;
} IconPaint;

#define ICON_COLOR(word_) (0xff000000u | (word_))
#define ICON_PAINT(table_, x0_, y0_, x1_, y1_)                                                                         \
    {{(x0_), (y0_)}, {(x1_), (y1_)}, (table_), (unsigned int)(EMBED_SIZEOF(table_) / EMBED_SIZEOF((table_)[0]))}

// the corner of the tile and of the line inside it, from the flat side at the left to the diagonal. Each place is from
// the corner of the square round the shape
static const IconPoint s_tile_corner[ICON_HALF] = {{0.0f, 210.1f}, {0.2f, 192.9f}, {0.9f, 175.8f},  {2.4f, 158.7f},
                                                   {5.1f, 141.7f}, {9.1f, 125.1f}, {14.7f, 108.8f}, {21.6f, 93.1f},
                                                   {30.0f, 78.2f}, {40.0f, 64.2f}, {51.5f, 51.5f}};
static const IconPoint s_ring_corner[ICON_HALF] = {{0.0f, 202.1f}, {0.0f, 185.0f}, {0.0f, 167.9f}, {0.1f, 150.8f},
                                                   {0.9f, 133.6f}, {3.2f, 116.7f}, {7.2f, 100.0f}, {13.0f, 83.9f},
                                                   {20.7f, 68.6f}, {30.3f, 54.4f}, {41.6f, 41.6f}};
#define ICON_RING 141.6f
#define ICON_RING_HALF 2.8f

// the colors of the ground, of the line inside the edge, and of the gaps between the panes. Then those of the glass of
// each pane, as the color of each turns at a place of its own. Then those of the wide sides of the panes, and of the
// sides that face a gap. Last are those of the bright line inside the wide sides.
static const Color s_ground_colors[] = {ICON_COLOR(0x0b0e1au), ICON_COLOR(0x0f1828u), ICON_COLOR(0x171f32u),
                                        ICON_COLOR(0x20293bu), ICON_COLOR(0x273345u)};
static const Color s_ring_colors[] = {ICON_COLOR(0x2c364bu), ICON_COLOR(0x3b475bu), ICON_COLOR(0x4b576eu),
                                      ICON_COLOR(0x5b6a82u)};
static const Color s_gap_colors[] = {ICON_COLOR(0x092754u), ICON_COLOR(0x142d44u), ICON_COLOR(0x22293bu),
                                     ICON_COLOR(0x394f5fu)};
static const Color s_bar_colors[] = {
    ICON_COLOR(0x4c6ca1u), ICON_COLOR(0x4f6698u), ICON_COLOR(0x546395u), ICON_COLOR(0x5d6a95u), ICON_COLOR(0x677598u),
    ICON_COLOR(0x7182a1u), ICON_COLOR(0x7b8ea9u), ICON_COLOR(0x8599b2u), ICON_COLOR(0x90a5bdu), ICON_COLOR(0x99b2c7u),
    ICON_COLOR(0xa3becfu), ICON_COLOR(0xaec9d7u), ICON_COLOR(0xb7d2deu), ICON_COLOR(0xc1dce7u), ICON_COLOR(0xc9e5eeu),
    ICON_COLOR(0xd2eef6u), ICON_COLOR(0xdaf5fcu), ICON_COLOR(0xdcf5fcu), ICON_COLOR(0xdcf5fcu), ICON_COLOR(0xdcf5fcu),
    ICON_COLOR(0xdcf5fcu), ICON_COLOR(0xddf5fau)};
static const Color s_side_pane_colors[] = {
    ICON_COLOR(0x165bdau), ICON_COLOR(0x1464d8u), ICON_COLOR(0x1670d6u), ICON_COLOR(0x167cd4u),
    ICON_COLOR(0x1888d3u), ICON_COLOR(0x1b94d0u), ICON_COLOR(0x1d9ed0u), ICON_COLOR(0x229ecau),
    ICON_COLOR(0x2b94c2u), ICON_COLOR(0x328ab8u), ICON_COLOR(0x3880b1u), ICON_COLOR(0x3d77a7u),
    ICON_COLOR(0x416ea0u), ICON_COLOR(0x47689cu), ICON_COLOR(0x4c6296u), ICON_COLOR(0x526194u)};
static const Color s_editor_colors[] = {
    ICON_COLOR(0x1f9fceu), ICON_COLOR(0x209fc9u), ICON_COLOR(0x2995c1u), ICON_COLOR(0x308cb8u), ICON_COLOR(0x3782adu),
    ICON_COLOR(0x3c78a5u), ICON_COLOR(0x426f9eu), ICON_COLOR(0x486898u), ICON_COLOR(0x4e6394u), ICON_COLOR(0x566290u),
    ICON_COLOR(0x5f6e93u), ICON_COLOR(0x6a799au), ICON_COLOR(0x7485a2u), ICON_COLOR(0x7d90a9u), ICON_COLOR(0x889cb5u),
    ICON_COLOR(0x93a9bfu), ICON_COLOR(0x9db6c9u), ICON_COLOR(0xa8c2d2u), ICON_COLOR(0xb2cedbu), ICON_COLOR(0xbdd8e4u),
    ICON_COLOR(0xc6e2edu), ICON_COLOR(0xd0ecf4u), ICON_COLOR(0xd8f3fbu), ICON_COLOR(0xdcf6fbu)};
static const Color s_status_colors[] = {
    ICON_COLOR(0x0a46e2u), ICON_COLOR(0x0945e2u), ICON_COLOR(0x0b48dfu), ICON_COLOR(0x0e50ddu), ICON_COLOR(0x1158d9u),
    ICON_COLOR(0x1363d8u), ICON_COLOR(0x156ed5u), ICON_COLOR(0x177bd3u), ICON_COLOR(0x1a88d1u), ICON_COLOR(0x1c94d0u),
    ICON_COLOR(0x1e9dcfu), ICON_COLOR(0x229ec9u), ICON_COLOR(0x2993c1u), ICON_COLOR(0x3189b6u), ICON_COLOR(0x3780adu),
    ICON_COLOR(0x3c76a4u), ICON_COLOR(0x426d9cu), ICON_COLOR(0x476698u), ICON_COLOR(0x4d6193u), ICON_COLOR(0x545f90u),
    ICON_COLOR(0x5b6790u), ICON_COLOR(0x667496u)};
static const Color s_side_colors[] = {
    ICON_COLOR(0x0f38bfu), ICON_COLOR(0x205ec1u), ICON_COLOR(0x33a9d8u), ICON_COLOR(0x3e94bcu), ICON_COLOR(0x496293u),
    ICON_COLOR(0x5d6f98u), ICON_COLOR(0x92b0ccu), ICON_COLOR(0xc4e7f1u), ICON_COLOR(0xb4d1deu), ICON_COLOR(0xb0ccd9u)};
static const Color s_slim_colors[] = {
    ICON_COLOR(0x3168d6u), ICON_COLOR(0x4a99dbu), ICON_COLOR(0x5fbddfu), ICON_COLOR(0x9cdff3u), ICON_COLOR(0x89a7cdu),
    ICON_COLOR(0x788db4u), ICON_COLOR(0xc2dcecu), ICON_COLOR(0xe0f9feu), ICON_COLOR(0xc3dfebu), ICON_COLOR(0x9abbccu)};
static const Color s_lit_colors[] = {
    ICON_COLOR(0x2662eau), ICON_COLOR(0x4793ecu), ICON_COLOR(0x7ee6fbu), ICON_COLOR(0x98e7f9u), ICON_COLOR(0x7c9fc9u),
    ICON_COLOR(0x8d9fc2u), ICON_COLOR(0xd3e7f5u), ICON_COLOR(0xf4ffffu), ICON_COLOR(0xe7f8fcu), ICON_COLOR(0xe1f4f9u)};
// The light that the glass gives to the tile round it. It is strong at the blue end and at the pale end, and weak
// between them.
static const Color s_light_colors[] = {0x99083ee4u, 0x9b1055dbu, 0x9e1780d4u, 0x99229fcbu, 0x7a3a7caau, 0x2e4d6293u,
                                       0x296e7e9du, 0x4f92a8bfu, 0x80b7d3dfu, 0x75d6f1f9u, 0x4cdcf5fcu};
// The pale line at the outer edge of the wide sides, and the light in the round corners.
static const Color s_pale_colors[] = {0x52d6f0ffu};
static const Color s_glint_colors[] = {0x59e4f1ffu};
static const IconPaint s_ground = ICON_PAINT(s_ground_colors, 183.0f, 841.0f, 795.0f, 229.0f);
static const IconPaint s_ring = ICON_PAINT(s_ring_colors, 277.8f, 846.5f, 748.3f, 174.5f);
static const IconPaint s_gap = ICON_PAINT(s_gap_colors, 314.5f, 709.5f, 708.0f, 316.0f);
static const IconPaint s_bar = ICON_PAINT(s_bar_colors, 378.2f, 444.2f, 645.8f, 176.8f);
static const IconPaint s_side_pane = ICON_PAINT(s_side_pane_colors, 234.5f, 602.5f, 415.5f, 421.5f);
static const IconPaint s_editor = ICON_PAINT(s_editor_colors, 434.5f, 660.5f, 731.5f, 363.5f);
static const IconPaint s_status = ICON_PAINT(s_status_colors, 378.2f, 847.2f, 645.8f, 579.8f);
static const IconPaint s_side = ICON_PAINT(s_side_colors, 270.5f, 753.5f, 755.0f, 269.0f);
static const IconPaint s_slim = ICON_PAINT(s_slim_colors, 316.5f, 707.5f, 708.0f, 316.0f);
static const IconPaint s_lit = ICON_PAINT(s_lit_colors, 276.5f, 747.5f, 745.0f, 279.0f);
static const IconPaint s_light = ICON_PAINT(s_light_colors, 279.5f, 744.5f, 745.0f, 279.0f);
static const IconPaint s_pale = ICON_PAINT(s_pale_colors, 0.0f, 0.0f, 1.0f, 1.0f);
static const IconPaint s_glint = ICON_PAINT(s_glint_colors, 0.0f, 0.0f, 1.0f, 1.0f);

// The four panes: the bar, the side, the editor and the status bar. Each has its square, and the depth of its sides
// at the left, the top, the right and the bottom. A side that faces a gap is slim. `round` is 1 where the top corners
// are round, 2 where the bottom corners are, and 0 for none. Last is the paint of its glass
typedef struct
{
    float left;
    float top;
    float right;
    float bottom;
    float depth[4];
    unsigned int round;
    const IconPaint *glass;
} IconPane;

#define ICON_WIDE 12.8f
#define ICON_SLIM 5.2f
#define ICON_ROUND 23.0f
#define ICON_PANES 4u
static const IconPane s_panes[ICON_PANES] = {
    {256.0f, 262.0f, 768.0f, 351.0f, {ICON_WIDE, ICON_WIDE, ICON_WIDE, ICON_SLIM}, 1u, &s_bar},
    {256.0f, 370.3f, 386.0f, 653.6f, {ICON_WIDE, ICON_SLIM, ICON_SLIM, ICON_SLIM}, 0u, &s_side_pane},
    {405.6f, 370.3f, 768.0f, 653.6f, {ICON_SLIM, ICON_SLIM, ICON_WIDE, ICON_SLIM}, 0u, &s_editor},
    {256.0f, 672.8f, 768.0f, 761.8f, {ICON_WIDE, ICON_SLIM, ICON_WIDE, ICON_WIDE}, 2u, &s_status},
};
// the squares of the gaps between the panes: left, top, right and bottom
static const float s_gaps[][4] = {
    {256.0f, 351.0f, 768.0f, 370.3f}, {256.0f, 653.6f, 768.0f, 672.8f}, {386.0f, 370.3f, 405.6f, 653.6f}};

// The icon as a call draws it: its pixels, its side, and the cover of the shape that the call fills. Then where its
// square starts in units, and the pixels of a unit. `alpha` is the alpha of each pixel for the glass by itself, and
// EMBED_NULL on the opaque ground of the tile. Then the shape in pixels, and the count of its points
typedef struct
{
    Color *pixels;
    unsigned int size;
    float *cover;
    float *alpha;
    float start;
    float scale;
    float corner[ICON_SHAPE * 2u];
    unsigned int corners;
} IconDraw;

typedef struct
{
    IconDraw *draw;
    const IconPaint *paint;
    const IconPoint *half;
    const IconPane *pane;
    IconPoint *point;
    const IconPoint *point_read;
    unsigned int count;
    float by;
    float left;
    float top;
    float right;
    float bottom;
    float x;
    float y;
    float share;
    unsigned int at;
    unsigned int end;
} ProgramIconCtx;

// the color of a paint at x, y in units, straight, with the opacity of the paint there
EMBED_INLINE Color icon_paint_at(const ProgramIconCtx *args)
{
    const IconPaint *const paint = args->paint;
    if (paint->colors == 1u)
    {
        return paint->color[0];
    }
    const float across = paint->to.x - paint->from.x;
    const float down = paint->to.y - paint->from.y;
    const float way = (((args->x - paint->from.x) * across) + ((args->y - paint->from.y) * down)) /
                      ((across * across) + (down * down));
    const float last = (float)(paint->colors - 1u);
    const float along = way * last;
    if (along <= 0.0f)
    {
        return paint->color[0];
    }
    if (along >= last)
    {
        return paint->color[paint->colors - 1u];
    }
    // the place is between the first color and the last, and its whole part is the color before it
    const unsigned int before = (unsigned int)along;
    const float part = along - (float)before;
    const Color one = paint->color[before];
    const Color other = paint->color[before + 1u];
    Color mixed = 0u;
    for (unsigned int shift = 0u; shift < 32u; shift += 8u)
    {
        const float from = (float)((one >> shift) & 0xffu);
        const float to = (float)((other >> shift) & 0xffu);
        // a mean of two bytes, rounded, is a byte
        mixed |= (Color)(from + ((to - from) * part) + 0.5f) << shift;
    }
    return mixed;
}

// the pixel `at` of the icon with the paint over it, at `share` of the opacity of the paint. The ground is opaque
EMBED_INLINE void icon_pixel_put(const ProgramIconCtx *args)
{
    const unsigned int column = args->at % args->draw->size;
    const unsigned int row = args->at / args->draw->size;
    // the middle of the pixel in units
    const float x = args->draw->start + (((float)column + 0.5f) / args->draw->scale);
    const float y = args->draw->start + (((float)row + 0.5f) / args->draw->scale);
    const Color color = EMBED_CALL(icon_paint_at, ProgramIconCtx, .paint = args->paint, .x = x, .y = y);
    const float share = args->share * (float)ALPHA_OF(color);
    // a share of 255, rounded, is a byte
    const Color over = (color & 0x00ffffffu) | ((Color)(share + 0.5f) << 24u);
    args->draw->pixels[args->at] =
        EMBED_CALL(raster_color.over, RasterCfg, .background_color = args->draw->pixels[args->at], .color = over);
}

// The shape of the draw filled with the paint, and its cover clear again. A shape with no paint is a hole in the glass
static void icon_shape_fill(const ProgramIconCtx *args)
{
    IconDraw *const draw = args->draw;
    EMBED_CALL(icons_cover.polygon_fill, IconsCoverCfg, .cover = draw->cover, .width = draw->size, .height = draw->size,
               .corner = draw->corner, .corners = draw->corners);
    // the rows and columns that the shape reaches
    float bound[4] = {draw->corner[0], draw->corner[1], draw->corner[0], draw->corner[1]};
    for (unsigned int each = 1u; each < draw->corners; each += 1u)
    {
        const float x = draw->corner[each * 2u];
        const float y = draw->corner[(each * 2u) + 1u];
        bound[0] = (x < bound[0]) ? x : bound[0];
        bound[1] = (y < bound[1]) ? y : bound[1];
        bound[2] = (x > bound[2]) ? x : bound[2];
        bound[3] = (y > bound[3]) ? y : bound[3];
    }
    const float side = (float)draw->size;
    // each bound is inside the icon after the clamp, and thus a small whole number
    const unsigned int first_x = (bound[0] > 0.0f) ? (unsigned int)bound[0] : 0u;
    const unsigned int first_y = (bound[1] > 0.0f) ? (unsigned int)bound[1] : 0u;
    const unsigned int end_x = (bound[2] < (side - 1.0f)) ? (unsigned int)bound[2] + 1u : draw->size;
    const unsigned int end_y = (bound[3] < (side - 1.0f)) ? (unsigned int)bound[3] + 1u : draw->size;
    for (unsigned int y = first_y; y < end_y; y += 1u)
    {
        for (unsigned int x = first_x; x < end_x; x += 1u)
        {
            const unsigned int at = (y * draw->size) + x;
            if (draw->cover[at] > 0.0f)
            {
                if (args->paint != EMBED_NULL)
                {
                    EMBED_CALL(icon_pixel_put, ProgramIconCtx, .draw = draw, .paint = args->paint, .at = at,
                               .share = draw->cover[at]);
                }
                if (draw->alpha != EMBED_NULL)
                {
                    // a shape with no paint takes what is there away
                    const float to = (args->paint != EMBED_NULL) ? 1.0f : 0.0f;
                    draw->alpha[at] += (to - draw->alpha[at]) * draw->cover[at];
                }
                draw->cover[at] = 0.0f;
            }
        }
    }
}

// a point in units added to the shape of the draw, in pixels
EMBED_INLINE void icon_point_put(const ProgramIconCtx *args)
{
    IconDraw *const draw = args->draw;
    draw->corner[draw->corners * 2u] = (args->x - draw->start) * draw->scale;
    draw->corner[(draw->corners * 2u) + 1u] = (args->y - draw->start) * draw->scale;
    draw->corners += 1u;
}

// the shape of the draw made of `count` points, and filled
static void icon_points_fill(const ProgramIconCtx *args)
{
    args->draw->corners = 0u;
    for (unsigned int each = 0u; each < args->count; each += 1u)
    {
        EMBED_CALL(icon_point_put, ProgramIconCtx, .draw = args->draw, .x = args->point_read[each].x,
                   .y = args->point_read[each].y);
    }
    EMBED_CALL(icon_shape_fill, ProgramIconCtx, .draw = args->draw, .paint = args->paint);
}

// the square from left, top to right, bottom, filled
EMBED_INLINE void icon_square_fill(const ProgramIconCtx *args)
{
    const IconPoint square[4] = {
        {args->left, args->top}, {args->right, args->top}, {args->right, args->bottom}, {args->left, args->bottom}};
    EMBED_CALL(icon_points_fill, ProgramIconCtx, .draw = args->draw, .paint = args->paint, .point_read = square,
               .count = 4u);
}

// The frame that starts at `left` at its left and its top and ends as far from the other sides. Its four corners have
// the curve of `half`. The points go the way of the clock from the end of the left side
EMBED_INLINE void icon_frame_points(const ProgramIconCtx *args)
{
    const float low = args->left;
    const float high = (2.0f * ICON_START) + ICON_SIDE - low;
    for (unsigned int each = 0u; each < ICON_CORNER; each += 1u)
    {
        const int before = each < ICON_HALF;
        const IconPoint *const from = &args->half[before ? each : (ICON_CORNER - 1u - each)];
        // past the diagonal the curve is its own mirror
        const float along = before ? from->x : from->y;
        const float down = before ? from->y : from->x;
        args->point[each] = (IconPoint){low + along, low + down};
        args->point[ICON_CORNER + each] = (IconPoint){high - down, low + along};
        args->point[(2u * ICON_CORNER) + each] = (IconPoint){high - along, high - down};
        args->point[(3u * ICON_CORNER) + each] = (IconPoint){low + down, high - along};
    }
}

// The point `at` of a line of points moved by `by` to the left of the way of the line. `end` is 1 where the line is a
// frame, and its last point then goes on to its first
EMBED_INLINE IconPoint icon_point_beside(const ProgramIconCtx *args)
{
    const unsigned int last = args->count - 1u;
    const unsigned int open_before = (args->at > 0u) ? (args->at - 1u) : 0u;
    const unsigned int open_after = (args->at < last) ? (args->at + 1u) : last;
    const unsigned int before = ((args->at == 0u) && (args->end != 0u)) ? last : open_before;
    const unsigned int after = ((args->at == last) && (args->end != 0u)) ? 0u : open_after;
    const float across = args->point_read[after].x - args->point_read[before].x;
    const float down = args->point_read[after].y - args->point_read[before].y;
    const float length = arith_root_f32((across * across) + (down * down));
    const float share = (length > 0.0f) ? (args->by / length) : 0.0f;
    return (IconPoint){args->point_read[args->at].x + (down * share), args->point_read[args->at].y - (across * share)};
}

// A line `by` wide to each side along `count` points, filled. The one side goes along the points, and the other side
// comes back. A frame closes each side on its own first point
static void icon_line_fill(const ProgramIconCtx *args)
{
    args->draw->corners = 0u;
    const unsigned int closed = args->end;
    for (unsigned int side = 0u; side < 2u; side += 1u)
    {
        for (unsigned int each = 0u; each < (args->count + closed); each += 1u)
        {
            const unsigned int back = (args->count + closed) - 1u - each;
            const unsigned int at = ((side == 0u) ? each : back) % args->count;
            const IconPoint point =
                EMBED_CALL(icon_point_beside, ProgramIconCtx, .point_read = args->point_read, .count = args->count,
                           .at = at, .end = closed, .by = (side == 0u) ? args->by : -args->by);
            EMBED_CALL(icon_point_put, ProgramIconCtx, .draw = args->draw, .x = point.x, .y = point.y);
        }
    }
    EMBED_CALL(icon_shape_fill, ProgramIconCtx, .draw = args->draw, .paint = args->paint);
}

// the points of the round corner about x, y from `left` quarters of a turn on, `by` its radius, put at `point`. The
// quarters go the way of the clock from the left
EMBED_INLINE void icon_arc_points(const ProgramIconCtx *args)
{
    for (unsigned int step = 0u; step <= ICON_ARC; step += 1u)
    {
        const float turn = (args->left + ((float)step / (float)ICON_ARC)) * (3.14159265f / 2.0f);
        args->point[step] =
            (IconPoint){args->x - (args->by * arith_cos_f32(turn)), args->y - (args->by * arith_sin_f32(turn))};
    }
}

// The square of a pane, filled. Each side moves in by `share` of its depth. The round corners have the radius `by`.
EMBED_INLINE void icon_pane_fill(const ProgramIconCtx *args)
{
    const IconPane *const pane = args->pane;
    const float left = pane->left + (pane->depth[0] * args->share);
    const float top = pane->top + (pane->depth[1] * args->share);
    const float right = pane->right - (pane->depth[2] * args->share);
    const float bottom = pane->bottom - (pane->depth[3] * args->share);
    if (pane->round == 0u)
    {
        EMBED_CALL(icon_square_fill, ProgramIconCtx, .draw = args->draw, .paint = args->paint, .left = left, .top = top,
                   .right = right, .bottom = bottom);
        return;
    }
    IconPoint point[(2u * (ICON_ARC + 1u)) + 2u];
    const int above = pane->round == 1u;
    const float center = above ? (top + args->by) : (bottom - args->by);
    // the round corners at the top go left to right, and those at the bottom right to left
    EMBED_CALL(icon_arc_points, ProgramIconCtx, .point = point, .left = above ? 0.0f : 2.0f,
               .x = above ? (left + args->by) : (right - args->by), .y = center, .by = args->by);
    EMBED_CALL(icon_arc_points, ProgramIconCtx, .point = point + ICON_ARC + 1u, .left = above ? 1.0f : 3.0f,
               .x = above ? (right - args->by) : (left + args->by), .y = center, .by = args->by);
    const float flat = above ? bottom : top;
    point[2u * (ICON_ARC + 1u)] = (IconPoint){above ? right : left, flat};
    point[(2u * (ICON_ARC + 1u)) + 1u] = (IconPoint){above ? left : right, flat};
    EMBED_CALL(icon_points_fill, ProgramIconCtx, .draw = args->draw, .paint = args->paint, .point_read = point,
               .count = (2u * (ICON_ARC + 1u)) + 2u);
}

// The sides of a pane that face a gap. Each goes from the edge of the pane in to its glass.
EMBED_INLINE void icon_slim_fill(const ProgramIconCtx *args)
{
    const IconPane *const pane = args->pane;
    const IconPoint outer[4] = {
        {pane->left, pane->top}, {pane->right, pane->top}, {pane->right, pane->bottom}, {pane->left, pane->bottom}};
    const IconPoint inner[4] = {{pane->left + pane->depth[0], pane->top + pane->depth[1]},
                                {pane->right - pane->depth[2], pane->top + pane->depth[1]},
                                {pane->right - pane->depth[2], pane->bottom - pane->depth[3]},
                                {pane->left + pane->depth[0], pane->bottom - pane->depth[3]}};
    for (unsigned int side = 0u; side < 4u; side += 1u)
    {
        // the side after the top is the right, and the depths start at the left
        if (pane->depth[(side + 1u) % 4u] < ICON_WIDE)
        {
            const unsigned int next = (side + 1u) % 4u;
            const IconPoint shape[4] = {outer[side], outer[next], inner[next], inner[side]};
            EMBED_CALL(icon_points_fill, ProgramIconCtx, .draw = args->draw, .paint = args->paint, .point_read = shape,
                       .count = 4u);
        }
    }
}

// a line along the wide sides of a pane, `x` in from them, `by` wide to each side of it and `y` short of its slim
// sides. Along a pane with round corners it goes round them, and along another it goes down its wide side
EMBED_INLINE void icon_side_line(const ProgramIconCtx *args)
{
    const IconPane *const pane = args->pane;
    const float in = args->x;
    IconPoint line[ICON_LINE];
    unsigned int count = 2u;
    if (pane->round == 0u)
    {
        const float across = (pane->depth[0] < ICON_WIDE) ? (pane->right - in) : (pane->left + in);
        line[0] = (IconPoint){across, pane->top + args->y};
        line[1] = (IconPoint){across, pane->bottom - args->y};
    }
    else
    {
        const int above = pane->round == 1u;
        const float radius = ICON_ROUND - in;
        const float reach = pane->left + ICON_ROUND;
        const float other = pane->right - ICON_ROUND;
        const float center = above ? (pane->top + ICON_ROUND) : (pane->bottom - ICON_ROUND);
        const float flat = above ? (pane->bottom - args->y) : (pane->top + args->y);
        line[0] = (IconPoint){above ? (pane->left + in) : (pane->right - in), flat};
        EMBED_CALL(icon_arc_points, ProgramIconCtx, .point = line + 1u, .left = above ? 0.0f : 2.0f,
                   .x = above ? reach : other, .y = center, .by = radius);
        EMBED_CALL(icon_arc_points, ProgramIconCtx, .point = line + ICON_ARC + 2u, .left = above ? 1.0f : 3.0f,
                   .x = above ? other : reach, .y = center, .by = radius);
        line[ICON_LINE - 1u] = (IconPoint){above ? (pane->right - in) : (pane->left + in), flat};
        count = ICON_LINE;
    }
    EMBED_CALL(icon_line_fill, ProgramIconCtx, .draw = args->draw, .paint = args->paint, .point_read = line,
               .count = count, .by = args->by);
}

// the light in the two round corners of a pane, from its edge in to its bright line
EMBED_INLINE void icon_glints_fill(const ProgramIconCtx *args)
{
    const IconPane *const pane = args->pane;
    if (pane->round == 0u)
    {
        return;
    }
    // how far in the diagonal of a round corner is, at the edge and at the bright line
    const float edge = ICON_ROUND * (1.0f - 0.70710678f);
    const float inner = 13.0f + ((ICON_ROUND - 13.0f) * (1.0f - 0.70710678f));
    const int above = pane->round == 1u;
    for (unsigned int right = 0u; right < 2u; right += 1u)
    {
        const float from_x = (right != 0u) ? (pane->right - edge) : (pane->left + edge);
        const float to_x = (right != 0u) ? (pane->right - inner) : (pane->left + inner);
        const IconPoint line[2] = {{from_x, above ? (pane->top + edge) : (pane->bottom - edge)},
                                   {to_x, above ? (pane->top + inner) : (pane->bottom - inner)}};
        EMBED_CALL(icon_line_fill, ProgramIconCtx, .draw = args->draw, .paint = &s_glint, .point_read = line,
                   .count = 2u, .by = 3.5f);
    }
}

// How much of the light round the panes a place has along one way. The place is `x`, and the panes go from `left` to
// `right`. It is a whole share well inside them, a half at their edge and none ICON_LIGHT_REACH outside
EMBED_INLINE float icon_light_share(const ProgramIconCtx *args)
{
    const float inside_left = args->x - args->left;
    const float inside_right = args->right - args->x;
    const float inside = (inside_left < inside_right) ? inside_left : inside_right;
    const float part = (inside + ICON_LIGHT_REACH) / (2.0f * ICON_LIGHT_REACH);
    const float bounded = (part < 0.0f) ? 0.0f : ((part > 1.0f) ? 1.0f : part);
    return bounded * bounded * (3.0f - (2.0f * bounded));
}

// the ground of the tile on each pixel, and the light of the glass over it. The glass by itself has the light alone
EMBED_INLINE void icon_ground_fill(const ProgramIconCtx *args)
{
    IconDraw *const draw = args->draw;
    for (unsigned int at = 0u; at < (draw->size * draw->size); at += 1u)
    {
        const unsigned int column = at % draw->size;
        const unsigned int row = at / draw->size;
        const float x = draw->start + (((float)column + 0.5f) / draw->scale);
        const float y = draw->start + (((float)row + 0.5f) / draw->scale);
        const float across =
            EMBED_CALL(icon_light_share, ProgramIconCtx, .x = x, .left = s_panes[0].left, .right = s_panes[0].right);
        const float down = EMBED_CALL(icon_light_share, ProgramIconCtx, .x = y, .left = s_panes[0].top,
                                      .right = s_panes[ICON_PANES - 1u].bottom);
        if (draw->alpha != EMBED_NULL)
        {
            // the light is the ground of the glass by itself, and its opacity is in the alpha of the pixel
            const Color light = EMBED_CALL(icon_paint_at, ProgramIconCtx, .paint = &s_light, .x = x, .y = y);
            draw->pixels[at] = light | 0xff000000u;
            draw->alpha[at] = across * down * ((float)ALPHA_OF(light) / 255.0f);
            continue;
        }
        draw->pixels[at] = EMBED_CALL(icon_paint_at, ProgramIconCtx, .paint = &s_ground, .x = x, .y = y);
        if ((across * down) > 0.0f)
        {
            EMBED_CALL(icon_pixel_put, ProgramIconCtx, .draw = draw, .paint = &s_light, .at = at,
                       .share = across * down);
        }
    }
}

// the four panes, each with its glass and its sides, and the gaps between them in `paint`
static void icon_panes_fill(const ProgramIconCtx *args)
{
    IconDraw *const draw = args->draw;
    for (unsigned int each = 0u; each < ICON_PANES; each += 1u)
    {
        const IconPane *const pane = &s_panes[each];
        // the pane whole in the paint of its wide sides, its slim sides, and its glass
        EMBED_CALL(icon_pane_fill, ProgramIconCtx, .draw = draw, .paint = &s_side, .pane = pane, .share = 0.0f,
                   .by = ICON_ROUND);
        EMBED_CALL(icon_slim_fill, ProgramIconCtx, .draw = draw, .paint = &s_slim, .pane = pane);
        EMBED_CALL(icon_pane_fill, ProgramIconCtx, .draw = draw, .paint = pane->glass, .pane = pane, .share = 1.0f,
                   .by = ICON_ROUND - ICON_WIDE + 2.0f);
        // the bright line at the inner edge of its wide sides, the light in its corners, and the pale line at its edge
        EMBED_CALL(icon_side_line, ProgramIconCtx, .draw = draw, .paint = &s_lit, .pane = pane, .x = 13.0f,
                   .y = ICON_SLIM, .by = 1.8f);
        EMBED_CALL(icon_glints_fill, ProgramIconCtx, .draw = draw, .pane = pane);
        EMBED_CALL(icon_side_line, ProgramIconCtx, .draw = draw, .paint = &s_pale, .pane = pane, .x = 1.7f, .y = 0.0f,
                   .by = 1.7f);
    }
    // a gap goes over the panes at its sides. At a small size it shares its pixels with them, and it still shows there
    for (unsigned int each = 0u; each < (EMBED_SIZEOF(s_gaps) / EMBED_SIZEOF(s_gaps[0])); each += 1u)
    {
        EMBED_CALL(icon_square_fill, ProgramIconCtx, .draw = draw, .paint = args->paint, .left = s_gaps[each][0],
                   .top = s_gaps[each][1], .right = s_gaps[each][2], .bottom = s_gaps[each][3]);
    }
}

// The covers for an icon of `size` pixels a side, `count` of them one after the other, each clear. EMBED_NULL where
// there is no size or the block gives no span
EMBED_INLINE float *icon_covers(const ProgramIconCtx *args)
{
    const unsigned long long bytes = (unsigned long long)args->at * args->at * args->count * EMBED_SIZEOF(float);
    if (bytes == 0ULL)
    {
        return EMBED_NULL;
    }
    float *const cover =
        (float *)(void *)EMBED_CALL(block_part.span, BlockPartCfg, .part = BLOCK_ICON_WORK, .bytes = bytes);
    if (cover != EMBED_NULL)
    {
        memor.set(&(MemoriaCfg){.dst = cover, .val = 0, .bytes = bytes});
    }
    return cover;
}

// the alpha of each pixel taken from a share from 0 to 1
static void icon_alpha_put(const ProgramIconCfg *args, const float *share)
{
    for (unsigned long long at = 0ULL; at < ((unsigned long long)args->size * args->size); at += 1ULL)
    {
        // a share from 0 to 1 by 255, rounded, is a byte
        const Color alpha = (Color)((share[at] * 255.0f) + 0.5f);
        args->pixels[at] = (args->pixels[at] & 0x00ffffffu) | (((alpha > 255u) ? 255u : alpha) << 24u);
    }
}

int program_icon_draw(const ProgramIconCfg *args)
{
    float *const cover = EMBED_CALL(icon_covers, ProgramIconCtx, .at = args->size, .count = 1u);
    if (cover == EMBED_NULL)
    {
        return 0;
    }
    IconDraw draw = {.pixels = args->pixels,
                     .size = args->size,
                     .cover = cover,
                     .start = ICON_START,
                     .scale = (float)args->size / ICON_SIDE};
    IconPoint frame[ICON_FRAME];
    EMBED_CALL(icon_ground_fill, ProgramIconCtx, .draw = &draw);
    EMBED_CALL(icon_frame_points, ProgramIconCtx, .point = frame, .half = s_ring_corner, .left = ICON_RING);
    EMBED_CALL(icon_line_fill, ProgramIconCtx, .draw = &draw, .paint = &s_ring, .point_read = frame,
               .count = ICON_FRAME, .end = 1u, .by = ICON_RING_HALF);
    EMBED_CALL(icon_panes_fill, ProgramIconCtx, .draw = &draw, .paint = &s_gap);
    // the cover of the tile is the alpha of the icon
    EMBED_CALL(icon_frame_points, ProgramIconCtx, .point = frame, .half = s_tile_corner, .left = ICON_START);
    draw.corners = 0u;
    for (unsigned int each = 0u; each < ICON_FRAME; each += 1u)
    {
        EMBED_CALL(icon_point_put, ProgramIconCtx, .draw = &draw, .x = frame[each].x, .y = frame[each].y);
    }
    EMBED_CALL(icons_cover.polygon_fill, IconsCoverCfg, .cover = cover, .width = draw.size, .height = draw.size,
               .corner = draw.corner, .corners = draw.corners);
    icon_alpha_put(args, cover);
    return 1;
}

int program_icon_glass(const ProgramIconCfg *args)
{
    float *const cover = EMBED_CALL(icon_covers, ProgramIconCtx, .at = args->size, .count = 2u);
    if (cover == EMBED_NULL)
    {
        return 0;
    }
    IconDraw draw = {.pixels = args->pixels,
                     .size = args->size,
                     .cover = cover,
                     .alpha = cover + ((unsigned long long)args->size * args->size),
                     .start = ICON_GLASS_START,
                     .scale = (float)args->size / ICON_GLASS_SIDE};
    EMBED_CALL(icon_ground_fill, ProgramIconCtx, .draw = &draw);
    EMBED_CALL(icon_panes_fill, ProgramIconCtx, .draw = &draw);
    icon_alpha_put(args, draw.alpha);
    return 1;
}

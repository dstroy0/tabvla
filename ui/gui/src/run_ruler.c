// tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
// SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
// run_ruler.c: the fuse and the time ruler under the rows of the Run pane (run_ruler.h). The CLI's job runs give the
// displayed run its times and its marks. This file holds the view alone
#include "run_ruler.h"

#include "../../../includes/develop/runner/job_runs.h"
#include "base/system_calls/system_calls.h"
#include "graphics/glass/glass.h"
#include "text/text.h"
#include "window/busy.h"
#include "window/frame.h"
#include "window/glyphs.h"

// the columns that the ruler marks at max, each one pixel
#define RULER_COLUMNS_MAX 8192

// the sizes in unscaled pixels: the thickness of the fuse, the length and the height of its waves, and the reach of its
// glow. Then the length of its heat behind the head, and the reach of the glow of the head and of its core
#define RULER_CORD 2
#define RULER_WAVE 150
#define RULER_WAVE_HEIGHT 2
#define RULER_GLOW 6
#define RULER_HEAT 170
#define RULER_HEAD 9
#define RULER_CORE 4

// The layers of the fuse, each a color of the palette: the ash, the burn, the fire and the core. The code draws
// the fuse in tiles, `RULER_TILE` columns wide and `RULER_BAND_MAX` rows high at max
#define RULER_ASH 0u
#define RULER_BURN 1u
#define RULER_FIRE 2u
#define RULER_WHITE 3u
#define RULER_LAYERS 4u
#define RULER_TILE 64
#define RULER_BAND_MAX 128

// the parts of a pixel that place the fuse. Then the least part of its color, at the start of the run
#define RULER_PARTS 256
#define RULER_FAINT 40

// the sparks of the head at one time, and the times that they change through
#define RULER_SPARKS 5u
#define RULER_SPARK_TIMES 4u

// the sizes in unscaled pixels: a line of the ruler between two times, a mark of the output and a mark of stderr. Then
// the space round a time, the size of its text, and the least space from one time to the next
#define RULER_SHORT 4
#define RULER_MARK_OUT 5
#define RULER_MARK_ERROR 9
#define RULER_PAD 4
#define RULER_TEXT 11u
#define RULER_TIME_LEAST 72

// how much time a notch of the wheel or a key leaves across, two thirds of it or three halves. Then the part of the
// time across that a key moves
#define RULER_ZOOM_LESS 2ULL
#define RULER_ZOOM_MORE 3ULL
#define RULER_KEY_PART 8ULL

#define RULER_SECOND_US 1000000ULL

// the milliseconds of one beat of the sputter, and the beats where the head is lit, one bit for each
#define RULER_SPUTTER_BEAT_MS 75ULL
#define RULER_SPUTTER_LIT 0x0a5u

// `color_` at the alpha `alpha_` of 255
#define RULER_ALPHA(color_, alpha_) (((color_) & 0x00ffffffu) | ((Color)(alpha_) << 24u))

// A step of the ruler: the microseconds from one time to the next, and the parts that its short lines divide it into
typedef struct
{
    unsigned long long step_us;
    unsigned int parts;
} RulerStep;

typedef struct
{
    const GuiRunRulerCfg *ruler;
    const GuiRunRulerView *view;
    const JobRunTime *time;
    unsigned long long us;
    unsigned int decimals;
    VerbaLinea *line;
    Rect rect;
    Color color;
    int x;
    int y;
    int width;
    int pixels;
    int head;
    int lit;
    unsigned int heat;
} RulerCtx;

// The sizes of the fuse in pixels at the scale of the pane. Then the column of its head and the row that its waves are
// about, in parts of a pixel. Then its heat, 0 to 255, and whether the head is lit. Last, whether the head is before
// the right edge
typedef struct
{
    int cord;
    int wave;
    int wave_height;
    int glow;
    int reach;
    int head_reach;
    int core_reach;
    int head;
    int middle;
    int heat;
    int lit;
    int inside;
} RulerFuse;

static const RulerStep s_steps[] = {
    {1000ULL, 5u},       {2000ULL, 4u},        {5000ULL, 5u},        {10000ULL, 5u},      {20000ULL, 4u},
    {50000ULL, 5u},      {100000ULL, 5u},      {200000ULL, 4u},      {500000ULL, 5u},     {1000000ULL, 5u},
    {2000000ULL, 4u},    {5000000ULL, 5u},     {10000000ULL, 5u},    {30000000ULL, 3u},   {60000000ULL, 6u},
    {120000000ULL, 4u},  {300000000ULL, 5u},   {600000000ULL, 5u},   {1800000000ULL, 3u}, {3600000000ULL, 6u},
    {7200000000ULL, 4u}, {21600000000ULL, 6u}, {86400000000ULL, 4u},
};

// the view, which fits the whole run until the wheel or a key changes it
static GuiRunRuler s_ruler = {.fitted = 1, .pointed_x = -1};

const GuiRunRuler *gui_run_ruler_state(void)
{
    return &s_ruler;
}

int gui_run_ruler_displayed(void)
{
    JobRunTime time;
    return EMBED_CALL(job_runs_time.read, JobRunsTimeCfg, .time_out = &time);
}

// the `pixels` of the page at the scale of the pane
EMBED_INLINE int ruler_scaled(const RulerCtx *args)
{
    return EMBED_CALL(window_frame_pixels.scale, FramePixelsCfg, .pixels = args->pixels, .scale = args->ruler->scale);
}

// The part of the run `time` that the ruler shows at the time of `ruler`. The view of another run fits that run. The
// whole run is across with an eighth more, which gives the head space before the right edge
EMBED_INLINE GuiRunRulerView ruler_view(const RulerCtx *args)
{
    const JobRunTime *const time = args->time;
    if (s_ruler.run != time->run)
    {
        s_ruler.run = time->run;
        s_ruler.fitted = 1;
    }
    const unsigned long long latest_ms = time->live ? args->ruler->now_ms : time->end_ms;
    GuiRunRulerView view = {0ULL, 0ULL, 0ULL};
    view.latest_us = (latest_ms > time->start_ms) ? (latest_ms - time->start_ms) * 1000ULL : 0ULL;
    const unsigned long long whole = view.latest_us + (view.latest_us / 8ULL);
    const unsigned long long fit = (whole > GUI_RUN_RULER_FIT_LEAST_US) ? whole : GUI_RUN_RULER_FIT_LEAST_US;
    if (s_ruler.fitted || (s_ruler.span_us >= fit))
    {
        s_ruler.fitted = 1;
        s_ruler.from_us = 0ULL;
        s_ruler.span_us = fit;
    }
    s_ruler.from_us = (s_ruler.from_us > fit - s_ruler.span_us) ? fit - s_ruler.span_us : s_ruler.from_us;
    view.from_us = s_ruler.from_us;
    view.span_us = s_ruler.span_us;
    return view;
}

int gui_run_ruler_view(const GuiRunRulerCfg *args)
{
    JobRunTime time;
    if (!EMBED_CALL(job_runs_time.read, JobRunsTimeCfg, .time_out = &time))
    {
        return 0;
    }
    *args->view_out = EMBED_CALL(ruler_view, RulerCtx, .ruler = args, .time = &time);
    return 1;
}

// the column of the moment `us` among `width` columns: -1 before the first, and `width` past the last
EMBED_INLINE int ruler_column(const RulerCtx *args)
{
    if (args->us < args->view->from_us)
    {
        return -1;
    }
    const unsigned long long after = args->us - args->view->from_us;
    // the columns are a positive count of pixels, and a column inside them is an int
    return (after >= args->view->span_us) ? args->width
                                          : (int)((after * (unsigned long long)args->width) / args->view->span_us);
}

// `rect` filled with `color`, cut to the ruler's clip, at its share of its colors
EMBED_INLINE void ruler_fill(const RulerCtx *args)
{
    EMBED_CALL(raster_rect_color.fill, RasterRectColorCfg, .raster = args->ruler->raster,
               .rect =
                   EMBED_CALL(raster_one.rect_intersect, RasterOneCfg, .one = args->rect, .other = args->ruler->clip),
               .color = FRAME_FADED(args->color, args->ruler->share));
}

// The moment `us` as a time with its unit. Under a minute it is seconds, `34.09 s`. From a minute it is minutes and
// seconds, `1:04`, and from an hour also hours, `1:02:04`. The seconds have `decimals` places
EMBED_INLINE void ruler_time_put(const RulerCtx *args)
{
    VerbaLinea *const line = args->line;
    const unsigned long long seconds = args->us / RULER_SECOND_US;
    const unsigned long long minutes = seconds / 60ULL;
    if (minutes >= 60ULL)
    {
        mmgr_line_decimal(line, minutes / 60ULL, 1u);
        mmgr_line_ch(line, ':');
    }
    if (minutes != 0ULL)
    {
        mmgr_line_decimal(line, minutes % 60ULL, (minutes >= 60ULL) ? 2u : 1u);
        mmgr_line_ch(line, ':');
    }
    mmgr_line_decimal(line, seconds % 60ULL, (minutes != 0ULL) ? 2u : 1u);
    if (args->decimals != 0u)
    {
        unsigned long long unit = RULER_SECOND_US;
        for (unsigned int place = 0u; place < args->decimals; place += 1u)
        {
            unit /= 10ULL;
        }
        mmgr_line_ch(line, '.');
        mmgr_line_decimal(line, (args->us % RULER_SECOND_US) / unit, args->decimals);
    }
    mmgr_line_put(line, (minutes == 0ULL) ? " s" : "");
}

// the text of `line` from `x` in `color`, centered in the height of `rect` and cut to the ruler's clip
EMBED_INLINE void ruler_text_draw(const RulerCtx *args)
{
    const GuiRunRulerCfg *const ruler = args->ruler;
    // a text's size is a positive count of pixels
    const unsigned int size = (unsigned int)EMBED_CALL(ruler_scaled, RulerCtx, .ruler = ruler, .pixels = RULER_TEXT);
    (void)EMBED_CALL(glyphs_face_size.text_draw, GlyphsFaceSizeCfg, .raster = ruler->raster, .face = FACE_HEAD,
                     .size = size, .x_f32 = (float)args->x,
                     .y = EMBED_CALL(glyphs_face.baseline, GlyphsFaceCfg, .face = FACE_HEAD, .size = size,
                                     .top = args->rect.y, .pixel_height = args->rect.height),
                     .text = args->line->out, .length = args->line->at, .color = FRAME_FADED(args->color, ruler->share),
                     .clip = ruler->clip);
}

// The heat of the fuse, 0 to 255: whole while the run goes on. After an end with 0 it goes as the flash does. After
// another end it goes as the sputter does
EMBED_INLINE unsigned int ruler_heat(const RulerCtx *args)
{
    if (args->time->live)
    {
        return 255u;
    }
    const unsigned long long now_ms = args->ruler->now_ms;
    const unsigned long long age = (now_ms > args->time->end_ms) ? now_ms - args->time->end_ms : 0ULL;
    const unsigned long long whole = args->time->ok ? GUI_RUN_FUSE_FLASH_MS : GUI_RUN_FUSE_SPUTTER_MS;
    // a part of 255 is inside an unsigned int
    return (age < whole) ? (unsigned int)(((whole - age) * 255ULL) / whole) : 0u;
}

// the row of the fuse at the column `x`, in parts of a pixel. Its waves are arcs, one up and one down
static int fuse_row(const RulerFuse *fuse, int x)
{
    const int along = ((x % fuse->wave) * 1024) / fuse->wave;
    const int half = along & 511;
    const int arc = (half * (512 - half)) / RULER_PARTS;
    return fuse->middle + ((along < 512) ? (arc * fuse->wave_height) : -(arc * fuse->wave_height));
}

// the part of 255 at the distance `from` of `reach`: whole at 0, less as the square goes, and none at `reach`
static int fuse_near(int from, int reach)
{
    const int left = (from < reach) ? ((reach - from) * 255) / reach : 0;
    return (left * left) / 255;
}

// The layers of the fuse at the column `x` and the row `y`, each 0 to 255, into `layers_out`. The burned cord goes from
// faint at the start to whole at the head. The heat behind the head is burn and then fire. The head glows round itself
static void fuse_layers(const RulerFuse *fuse, int x, int y, int *layers_out)
{
    const int row = (y * RULER_PARTS) + (RULER_PARTS / 2);
    int ash = 0;
    int burn = 0;
    int fire = 0;
    int white = 0;
    if (x <= fuse->head)
    {
        const int away = row - fuse_row(fuse, x);
        const int distance = (away < 0) ? -away : away;
        const int cover = ((fuse->cord * (RULER_PARTS / 2)) + (RULER_PARTS / 2)) - distance;
        const int cord = (cover <= 0) ? 0 : ((cover >= RULER_PARTS) ? 255 : ((cover * 255) / RULER_PARTS));
        const int glow = fuse_near(distance, fuse->glow * RULER_PARTS);
        const int along = (fuse->head > 0) ? RULER_FAINT + ((x * (255 - RULER_FAINT)) / fuse->head) : 255;
        const int near = fuse->inside ? fuse_near(fuse->head - x, fuse->reach) : 0;
        const int body = (cord > glow / 3) ? cord : glow / 3;
        const int hot = (cord > glow / 2) ? cord : glow / 2;
        ash = (cord * along) / 255;
        burn = (((body * along) / 255) * fuse->heat) / 255;
        fire = (((hot * near) / 255) * fuse->heat) / 255;
    }
    if (fuse->inside && fuse->lit)
    {
        const int across = x - fuse->head;
        const int down = (row - fuse_row(fuse, fuse->head)) / RULER_PARTS;
        const int square = (across * across) + (down * down);
        const int round = (fuse_near(square, fuse->head_reach * fuse->head_reach) * fuse->heat) / 255;
        fire = (round > fire) ? round : fire;
        white = (fuse_near(square, fuse->core_reach * fuse->core_reach) * fuse->heat) / 255;
    }
    layers_out[RULER_ASH] = ash;
    layers_out[RULER_BURN] = burn;
    layers_out[RULER_FIRE] = fire;
    layers_out[RULER_WHITE] = white;
}

// The sparks of the head `head` at the row `y` of the raster, which change at each frame. Each is a line from the head
EMBED_INLINE void ruler_sparks_draw(const RulerCtx *args)
{
    // the end of each spark from the head in unscaled pixels, across and down
    static const signed char s_sparks[RULER_SPARK_TIMES][RULER_SPARKS][2] = {
        {{-6, -9}, {3, -10}, {9, -5}, {10, 3}, {-3, 7}},
        {{-2, -11}, {7, -8}, {12, -2}, {6, 7}, {-7, -5}},
        {{-8, -7}, {1, -9}, {8, -9}, {9, 5}, {2, 9}},
        {{-4, -10}, {5, -11}, {11, -6}, {8, 1}, {-5, 6}},
    };
    const GuiRunRulerCfg *const ruler = args->ruler;
    const unsigned int time = (unsigned int)(ruler->now_ms / GUI_RUN_FUSE_STEP_MS) % RULER_SPARK_TIMES;
    const int x = ruler->rect.x + args->head;
    for (unsigned int at = 0u; at < RULER_SPARKS; at += 1u)
    {
        const signed char *const spark = s_sparks[time][at];
        EMBED_CALL(
            raster_color_x_0.line, RasterColorX0Cfg, .raster = ruler->raster,
            .color = FRAME_FADED(RULER_ALPHA(ruler->palette->fuse_fire, (args->heat * 2u) / 3u), ruler->share), .x0 = x,
            .y0 = args->y, .x1 = x + EMBED_CALL(ruler_scaled, RulerCtx, .ruler = ruler, .pixels = spark[0]),
            .y1 = args->y + EMBED_CALL(ruler_scaled, RulerCtx, .ruler = ruler, .pixels = spark[1]),
            .clip = EMBED_CALL(raster_one.rect_intersect, RasterOneCfg, .one = args->rect, .other = ruler->clip));
    }
}

// The fuse in `rect`. The part that burned is a cord that fades toward the start of the run, and it is hotter near the
// head. The part that the run did not reach is a line, while the run goes on. The flash lights the whole height
EMBED_INLINE void ruler_fuse_draw(const RulerCtx *args)
{
    static unsigned char s_layers[RULER_LAYERS][RULER_TILE * RULER_BAND_MAX];
    const GuiRunRulerCfg *const ruler = args->ruler;
    const Palette *const palette = ruler->palette;
    const Color colors[RULER_LAYERS] = {palette->fuse_ash, palette->fuse_burn, palette->fuse_fire, palette->fuse_core};
    const Rect rect = args->rect;
    const int height = (rect.height < RULER_BAND_MAX) ? rect.height : RULER_BAND_MAX;
    const int head =
        EMBED_CALL(ruler_column, RulerCtx, .view = args->view, .us = args->view->latest_us, .width = args->width);
    const unsigned int heat = EMBED_CALL(ruler_heat, RulerCtx, .ruler = ruler, .time = args->time);
    // the sputter lights the head at some beats and not at others
    const unsigned long long age = (ruler->now_ms > args->time->end_ms) ? ruler->now_ms - args->time->end_ms : 0ULL;
    const int beat = ((RULER_SPUTTER_LIT >> ((age / RULER_SPUTTER_BEAT_MS) & 31ULL)) & 1u) != 0u;
    const int still = EMBED_CALL(window_busy.state, BusyCfg)->still;
    const int pulse = !still && (((ruler->now_ms / GUI_RUN_FUSE_STEP_MS) & 1ULL) != 0ULL);
    if (!args->time->live && args->time->ok && (heat != 0u))
    {
        EMBED_CALL(ruler_fill, RulerCtx, .ruler = ruler, .rect = rect,
                   .color = RULER_ALPHA(palette->fuse_fire, heat / 2u));
    }
    if (args->time->live && (head < args->width))
    {
        const int from = (head > 0) ? head : 0;
        const int one = EMBED_CALL(ruler_scaled, RulerCtx, .ruler = ruler, .pixels = 1);
        EMBED_CALL(ruler_fill, RulerCtx, .ruler = ruler,
                   .rect = (Rect){rect.x + from, rect.y + ((height - one) / 2), args->width - from, one},
                   .color = palette->fuse_ash);
    }
    if (head < 0)
    {
        return;
    }
    const RulerFuse fuse = {
        .cord = EMBED_CALL(ruler_scaled, RulerCtx, .ruler = ruler, .pixels = RULER_CORD),
        .wave = EMBED_CALL(ruler_scaled, RulerCtx, .ruler = ruler, .pixels = RULER_WAVE),
        .wave_height = EMBED_CALL(ruler_scaled, RulerCtx, .ruler = ruler, .pixels = RULER_WAVE_HEIGHT),
        .glow = EMBED_CALL(ruler_scaled, RulerCtx, .ruler = ruler, .pixels = RULER_GLOW),
        .reach = EMBED_CALL(ruler_scaled, RulerCtx, .ruler = ruler, .pixels = RULER_HEAT),
        .head_reach = EMBED_CALL(ruler_scaled, RulerCtx, .ruler = ruler, .pixels = RULER_HEAD + pulse),
        .core_reach = EMBED_CALL(ruler_scaled, RulerCtx, .ruler = ruler, .pixels = RULER_CORE),
        .head = head,
        .middle = (height * RULER_PARTS) / 2,
        // a heat is at max 255
        .heat = (int)heat,
        .lit = args->time->live || ((heat != 0u) && (args->time->ok || beat)),
        .inside = head < args->width,
    };
    const int past = head + fuse.head_reach + 1;
    const int columns = (past < args->width) ? past : args->width;
    for (int left = 0; left < columns; left += RULER_TILE)
    {
        const int width = (columns - left < RULER_TILE) ? columns - left : RULER_TILE;
        for (int y = 0; y < height; y += 1)
        {
            for (int x = 0; x < width; x += 1)
            {
                int layers[RULER_LAYERS];
                fuse_layers(&fuse, left + x, y, layers);
                for (unsigned int layer = 0u; layer < RULER_LAYERS; layer += 1u)
                {
                    // a layer is 0 to 255, which a byte carries
                    s_layers[layer][(y * width) + x] = (unsigned char)layers[layer];
                }
            }
        }
        for (unsigned int layer = 0u; layer < RULER_LAYERS; layer += 1u)
        {
            // the width and the height are positive counts of pixels
            const RasterMask layer_mask = {
                .width = (unsigned int)width, .height = (unsigned int)height, .cover = s_layers[layer]};
            EMBED_CALL(raster_xy_color.mask_bits, RasterXYColorCfg, .raster = ruler->raster, .mask_bits = &layer_mask,
                       .x = rect.x + left, .y = rect.y, .color = FRAME_FADED(colors[layer], ruler->share),
                       .clip = ruler->clip);
        }
    }
    if (fuse.inside && fuse.lit && !still)
    {
        EMBED_CALL(ruler_sparks_draw, RulerCtx, .ruler = ruler, .rect = rect, .head = rect.x - ruler->rect.x + head,
                   .y = rect.y + (fuse_row(&fuse, head) / RULER_PARTS), .heat = heat);
    }
}

// the step of the ruler whose times have space for their text: the last one doubled where none in the table does
EMBED_INLINE RulerStep ruler_step(const RulerCtx *args)
{
    const unsigned int last = (EMBED_SIZEOF(s_steps) / EMBED_SIZEOF(s_steps[0])) - 1u;
    // the width and the least space are positive counts of pixels
    const unsigned long long least =
        (args->view->span_us *
         (unsigned long long)EMBED_CALL(ruler_scaled, RulerCtx, .ruler = args->ruler, .pixels = RULER_TIME_LEAST)) /
        (unsigned long long)args->width;
    unsigned int at = 0u;
    while ((at < last) && (s_steps[at].step_us < least))
    {
        at += 1u;
    }
    RulerStep step = s_steps[at];
    while (step.step_us < least)
    {
        step.step_us *= 2ULL;
    }
    return step;
}

// the lines of the ruler in `rect`: a long one with its time at each step, and the short ones between them
EMBED_INLINE void ruler_times_draw(const RulerCtx *args)
{
    const GuiRunRulerCfg *const ruler = args->ruler;
    const Palette *const palette = ruler->palette;
    const Rect rect = args->rect;
    const RulerStep step = EMBED_CALL(ruler_step, RulerCtx, .ruler = ruler, .view = args->view, .width = args->width);
    const unsigned int decimals = (step.step_us >= RULER_SECOND_US) ? 0u
                                  : (step.step_us >= 100000ULL)     ? 1u
                                  : (step.step_us >= 10000ULL)      ? 2u
                                                                    : 3u;
    const int pad = EMBED_CALL(ruler_scaled, RulerCtx, .ruler = ruler, .pixels = RULER_PAD);
    const int shorter = EMBED_CALL(ruler_scaled, RulerCtx, .ruler = ruler, .pixels = RULER_SHORT);
    const int marks = EMBED_CALL(ruler_scaled, RulerCtx, .ruler = ruler, .pixels = RULER_MARK_ERROR);
    const unsigned long long end = args->view->from_us + args->view->span_us;
    for (unsigned long long at = args->view->from_us / step.step_us; (at * step.step_us) < end; at += 1ULL)
    {
        for (unsigned int each = 0u; each < step.parts; each += 1u)
        {
            const unsigned long long us = (at * step.step_us) + ((step.step_us * each) / step.parts);
            const int column = EMBED_CALL(ruler_column, RulerCtx, .view = args->view, .us = us, .width = args->width);
            if ((column >= 0) && (column < args->width))
            {
                EMBED_CALL(ruler_fill, RulerCtx, .ruler = ruler,
                           .rect = (Rect){rect.x + column, rect.y, 1, (each == 0u) ? rect.height : shorter},
                           .color = palette->line);
            }
        }
        // the time of a line left of the view can still reach into it. That line is less than a step before the view
        const unsigned long long us = at * step.step_us;
        const int before =
            (us < args->view->from_us)
                ? (int)(((args->view->from_us - us) * (unsigned long long)args->width) / args->view->span_us)
                : 0;
        const int column = EMBED_CALL(ruler_column, RulerCtx, .view = args->view, .us = us, .width = args->width);
        char text[32];
        VerbaLinea line = {text, EMBED_SIZEOF(text), 0ULL};
        EMBED_CALL(ruler_time_put, RulerCtx, .line = &line, .us = us, .decimals = decimals);
        EMBED_CALL(ruler_text_draw, RulerCtx, .ruler = ruler, .line = &line,
                   .x = rect.x + ((column < 0) ? -before : column) + pad,
                   .rect = (Rect){rect.x, rect.y + marks, rect.width, rect.height - marks}, .color = palette->text_3);
    }
}

// The marks of the output on the ruler in `rect`, which the fuse and the ruler are in. The start of a step is a line
// through both. The output is a short mark at the top of the ruler, and stderr is a longer one in the error color
EMBED_INLINE void ruler_marks_draw(const RulerCtx *args)
{
    static unsigned char s_marks[RULER_COLUMNS_MAX];
    const GuiRunRulerCfg *const ruler = args->ruler;
    const Palette *const palette = ruler->palette;
    const Rect rect = args->rect;
    // the columns are a positive count
    if (EMBED_CALL(job_runs_time.marks, JobRunsTimeCfg, .from_us = args->view->from_us, .span_us = args->view->span_us,
                   .columns = (unsigned int)args->width, .marks_out = s_marks) == 0u)
    {
        return;
    }
    const int out = EMBED_CALL(ruler_scaled, RulerCtx, .ruler = ruler, .pixels = RULER_MARK_OUT);
    const int error = EMBED_CALL(ruler_scaled, RulerCtx, .ruler = ruler, .pixels = RULER_MARK_ERROR);
    const int fuse = EMBED_CALL(ruler_scaled, RulerCtx, .ruler = ruler, .pixels = GUI_RUN_FUSE_HEIGHT);
    // the columns with one mark next to each other are one rectangle
    for (int column = 0; column < args->width;)
    {
        const unsigned int mark = s_marks[column];
        int past = column + 1;
        while ((past < args->width) && (s_marks[past] == mark))
        {
            past += 1;
        }
        const int x = rect.x + column;
        const int width = past - column;
        if ((mark & JOB_RUN_MARK(JOB_RUN_COMMAND)) != 0u)
        {
            EMBED_CALL(ruler_fill, RulerCtx, .ruler = ruler, .rect = (Rect){x, rect.y, width, rect.height},
                       .color = palette->signal);
        }
        if ((mark & JOB_RUN_MARK(JOB_RUN_STDERR)) != 0u)
        {
            EMBED_CALL(ruler_fill, RulerCtx, .ruler = ruler, .rect = (Rect){x, rect.y + fuse, width, error},
                       .color = palette->error);
        }
        else if ((mark & JOB_RUN_MARK(JOB_RUN_STDOUT)) != 0u)
        {
            EMBED_CALL(ruler_fill, RulerCtx, .ruler = ruler, .rect = (Rect){x, rect.y + fuse, width, out},
                       .color = palette->text_2);
        }
        column = past;
    }
}

// The pointer's line through the fuse and the ruler in `rect`, with its time. The time is at the right of the line, or
// at the left where the right has no space
EMBED_INLINE void ruler_pointed_draw(const RulerCtx *args)
{
    const GuiRunRulerCfg *const ruler = args->ruler;
    const Palette *const palette = ruler->palette;
    const Rect rect = args->rect;
    const int column = s_ruler.pointed_x - rect.x;
    if ((s_ruler.pointed_x < 0) || (column < 0) || (column >= args->width))
    {
        return;
    }
    // the column is inside the width, two positive counts
    const unsigned long long us =
        args->view->from_us + ((args->view->span_us * (unsigned long long)column) / (unsigned long long)args->width);
    char text[32];
    VerbaLinea line = {text, EMBED_SIZEOF(text), 0ULL};
    EMBED_CALL(ruler_time_put, RulerCtx, .line = &line, .us = us,
               .decimals = ((args->view->span_us / (unsigned long long)args->width) < 10000ULL) ? 3u : 2u);
    const int pad = EMBED_CALL(ruler_scaled, RulerCtx, .ruler = ruler, .pixels = RULER_PAD);
    // a text's size is a positive count of pixels
    const float across =
        EMBED_CALL(glyphs_face_size.text_width, GlyphsFaceSizeCfg, .face = FACE_HEAD,
                   .size = (unsigned int)EMBED_CALL(ruler_scaled, RulerCtx, .ruler = ruler, .pixels = RULER_TEXT),
                   .text = text, .length = line.at);
    const int width = (int)(across + 0.5f) + (2 * pad);
    const int left = (column + width < args->width) ? column + 1 : column - width;
    const int fuse = EMBED_CALL(ruler_scaled, RulerCtx, .ruler = ruler, .pixels = GUI_RUN_FUSE_HEIGHT);
    EMBED_CALL(ruler_fill, RulerCtx, .ruler = ruler, .rect = (Rect){rect.x + column, rect.y, 1, rect.height},
               .color = palette->text);
    EMBED_CALL(ruler_fill, RulerCtx, .ruler = ruler, .rect = (Rect){rect.x + left, rect.y, width, fuse},
               .color = palette->line);
    EMBED_CALL(ruler_text_draw, RulerCtx, .ruler = ruler, .line = &line, .x = rect.x + left + pad,
               .rect = (Rect){rect.x + left, rect.y, width, fuse}, .color = palette->text);
}

// the part of the rectangle of the ruler that its time is in, with the space left and right of it
EMBED_INLINE Rect ruler_inner(const RulerCtx *args)
{
    const Rect rect = args->ruler->rect;
    const int pad = EMBED_CALL(ruler_scaled, RulerCtx, .ruler = args->ruler, .pixels = GUI_RUN_RULER_PAD);
    return (Rect){rect.x + pad, rect.y, rect.width - (2 * pad), rect.height};
}

void gui_run_ruler_draw(const GuiRunRulerCfg *args)
{
    JobRunTime time;
    const Rect rect = EMBED_CALL(ruler_inner, RulerCtx, .ruler = args);
    if ((rect.width <= 0) || !EMBED_CALL(job_runs_time.read, JobRunsTimeCfg, .time_out = &time))
    {
        return;
    }
    const GuiRunRulerView view = EMBED_CALL(ruler_view, RulerCtx, .ruler = args, .time = &time);
    const int width = (rect.width < RULER_COLUMNS_MAX) ? rect.width : RULER_COLUMNS_MAX;
    const int fuse = EMBED_CALL(ruler_scaled, RulerCtx, .ruler = args, .pixels = GUI_RUN_FUSE_HEIGHT);
    const int one = EMBED_CALL(ruler_scaled, RulerCtx, .ruler = args, .pixels = 1);
    const Rect under = {rect.x, rect.y + fuse, rect.width, rect.height - fuse};
    EMBED_CALL(ruler_times_draw, RulerCtx, .ruler = args, .view = &view, .rect = under, .width = width);
    EMBED_CALL(ruler_marks_draw, RulerCtx, .ruler = args, .view = &view, .rect = rect, .width = width);
    EMBED_CALL(ruler_fuse_draw, RulerCtx, .ruler = args, .view = &view, .time = &time,
               .rect = (Rect){rect.x, rect.y, rect.width, fuse}, .width = width);
    // the line over the fuse is in signal while the ruler has the keys
    EMBED_CALL(ruler_fill, RulerCtx, .ruler = args, .rect = (Rect){args->rect.x, rect.y, args->rect.width, one},
               .color = args->keys_on ? args->palette->signal : args->palette->line);
    EMBED_CALL(ruler_pointed_draw, RulerCtx, .ruler = args, .view = &view, .rect = rect, .width = width);
}

// The time across less where `lit`, and else more. The moment at the column `x` of `width` columns stays in its place
EMBED_INLINE void ruler_zoom(const RulerCtx *args)
{
    // the column and the width are positive counts of pixels
    const unsigned long long column =
        (unsigned long long)((args->x > 0) ? ((args->x < args->width) ? args->x : args->width) : 0);
    const unsigned long long columns = (unsigned long long)args->width;
    const unsigned long long us = args->view->from_us + ((args->view->span_us * column) / columns);
    const unsigned long long changed = args->lit ? (args->view->span_us * RULER_ZOOM_LESS) / RULER_ZOOM_MORE
                                                 : (args->view->span_us * RULER_ZOOM_MORE) / RULER_ZOOM_LESS;
    const unsigned long long span = (changed > GUI_RUN_RULER_LEAST_US) ? changed : GUI_RUN_RULER_LEAST_US;
    const unsigned long long before = (span * column) / columns;
    s_ruler.fitted = 0;
    s_ruler.span_us = span;
    s_ruler.from_us = (us > before) ? us - before : 0ULL;
    // a view as wide as the whole run fits it, and the left edge stays inside the run
    (void)EMBED_CALL(ruler_view, RulerCtx, .ruler = args->ruler, .time = args->time);
}

int gui_run_ruler_pointer(const GuiRunRulerCfg *args)
{
    JobRunTime time;
    const Rect rect = EMBED_CALL(ruler_inner, RulerCtx, .ruler = args);
    if ((rect.width <= 0) || !EMBED_CALL(job_runs_time.read, JobRunsTimeCfg, .time_out = &time))
    {
        return 0;
    }
    const GuiRunRulerView view = EMBED_CALL(ruler_view, RulerCtx, .ruler = args, .time = &time);
    const int on =
        EMBED_CALL(glass_raster_rect.rect_holds, RasterRectCfg, .rect = args->rect, .x = args->x, .y = args->y);
    const int was_x = s_ruler.pointed_x;
    s_ruler.pointed_x = (on || (args->act == GUI_RUN_RULER_DRAG)) ? args->x : -1;
    switch (args->act)
    {
    case GUI_RUN_RULER_WHEEL:
        if (!on || (args->rows == 0))
        {
            return 0;
        }
        EMBED_CALL(ruler_zoom, RulerCtx, .ruler = args, .view = &view, .time = &time, .x = args->x - rect.x,
                   .width = rect.width, .lit = args->rows < 0);
        return 1;
    case GUI_RUN_RULER_PRESS:
        s_ruler.keys = 1;
        s_ruler.fitted = (args->clicks > 1u) ? 1 : s_ruler.fitted;
        s_ruler.dragged_x = args->x;
        s_ruler.dragged_from_us = (args->clicks > 1u) ? 0ULL : view.from_us;
        return 1;
    case GUI_RUN_RULER_DRAG: {
        if (s_ruler.fitted)
        {
            return s_ruler.pointed_x != was_x;
        }
        // the moment under the pointer at the press stays under it
        const int moved = args->x - s_ruler.dragged_x;
        const unsigned long long by =
            (view.span_us * (unsigned long long)((moved < 0) ? -moved : moved)) / (unsigned long long)rect.width;
        const unsigned long long from = s_ruler.dragged_from_us;
        s_ruler.from_us = (moved < 0) ? from + by : ((from > by) ? from - by : 0ULL);
        (void)EMBED_CALL(ruler_view, RulerCtx, .ruler = args, .time = &time);
        return 1;
    }
    default:
        return s_ruler.pointed_x != was_x;
    }
}

int gui_run_ruler_key(const GuiRunRulerCfg *args)
{
    GuiRunRulerView view;
    GuiRunRulerCfg read = *args;
    read.view_out = &view;
    if (!s_ruler.keys || !gui_run_ruler.view(&read))
    {
        return 0;
    }
    const int left = cellul.eq(&(CatenaFinitaCfg){.src = args->name, .other = "Left", .cap = 16ULL});
    if (!left && !cellul.eq(&(CatenaFinitaCfg){.src = args->name, .other = "Right", .cap = 16ULL}))
    {
        return 0;
    }
    const unsigned long long by = view.span_us / RULER_KEY_PART;
    s_ruler.from_us = left ? ((view.from_us > by) ? view.from_us - by : 0ULL) : view.from_us + by;
    (void)gui_run_ruler.view(&read);
    return 1;
}

int gui_run_ruler_text(const GuiRunRulerCfg *args)
{
    JobRunTime time;
    if (!s_ruler.keys || (args->length == 0ULL) || !EMBED_CALL(job_runs_time.read, JobRunsTimeCfg, .time_out = &time))
    {
        return 0;
    }
    const GuiRunRulerView view = EMBED_CALL(ruler_view, RulerCtx, .ruler = args, .time = &time);
    // the character = is the key of + with no Shift
    switch (args->text[0])
    {
    case '+':
    case '=':
    case '-':
        // the moment in the middle of the ruler stays in its place
        EMBED_CALL(ruler_zoom, RulerCtx, .ruler = args, .view = &view, .time = &time, .x = 1, .width = 2,
                   .lit = args->text[0] != '-');
        break;
    case '0':
        s_ruler.fitted = 1;
        break;
    default:
        break;
    }
    return 1;
}

void gui_run_ruler_keys_set(const GuiRunRulerCfg *args)
{
    s_ruler.keys = args->keys_on;
}

unsigned long long gui_run_ruler_deadline_ms(const GuiRunRulerCfg *args)
{
    JobRunTime time;
    if (!args->displayed || !EMBED_CALL(job_runs_time.read, JobRunsTimeCfg, .time_out = &time))
    {
        return 0ULL;
    }
    // the frame after the flash or the sputter shows the fuse dark
    const unsigned long long burns_ms =
        (time.ok ? GUI_RUN_FUSE_FLASH_MS : GUI_RUN_FUSE_SPUTTER_MS) + GUI_RUN_FUSE_STEP_MS;
    if (!time.live && (s_ruler.step_ms >= time.end_ms + burns_ms))
    {
        return 0ULL;
    }
    const unsigned long long next = s_ruler.step_ms + GUI_RUN_FUSE_STEP_MS;
    return (next > args->now_ms) ? next : args->now_ms;
}

int gui_run_ruler_step(const GuiRunRulerCfg *args)
{
    const unsigned long long due_ms = gui_run_ruler.deadline_ms(args);
    if ((due_ms == 0ULL) || (due_ms > args->now_ms))
    {
        return 0;
    }
    s_ruler.step_ms = args->now_ms;
    return 1;
}

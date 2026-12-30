// tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
// SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
// run_ruler.h: the fuse and the time ruler under the rows of the Run pane (run.h). Both show the displayed run on one
// line of time. The fuse burns from the start of the run, and its head is at the latest moment. It flashes when the run
// ends with 0, and it sputters dark when the run ends in another way.
//
// The ruler has a line and a time at each step. It marks the start of each step of the job and each line of output, in
// the error color where the line is from stderr. The time under the pointer shows next to it.
//
// The view of the ruler fits the whole run, or it is a part of the run. The wheel and the keys + and - change how much
// time is across, to a few milliseconds. A drag and the keys Left and Right move the part. The key 0 and a double press
// fit the whole run again. The view is static state of run_ruler.c, one for each program
#ifndef GUI_RUN_RULER_H
#define GUI_RUN_RULER_H
#include "embed_dispatch_layout.h"
#include "graphics/raster/raster.h"
#include "window/palette.h"

typedef struct GuiRunRulerCfg GuiRunRulerCfg;

// the heights of the fuse and of the ruler, and the space left and right of their time, in unscaled pixels
#define GUI_RUN_FUSE_HEIGHT 24
#define GUI_RUN_RULER_PAD 12
#define GUI_RUN_RULER_HEIGHT 28

// the least time across in microseconds, and the least that the whole run takes
#define GUI_RUN_RULER_LEAST_US 4000ULL
#define GUI_RUN_RULER_FIT_LEAST_US 100000ULL

// the milliseconds between two frames of the fuse, and the milliseconds that the flash and the sputter last
#define GUI_RUN_FUSE_STEP_MS 100ULL
#define GUI_RUN_FUSE_FLASH_MS 600ULL
#define GUI_RUN_FUSE_SPUTTER_MS 900ULL

// what the pointer does on the ruler: it moves, it turns the wheel, it presses, or it moves in a drag
#define GUI_RUN_RULER_MOVE 0u
#define GUI_RUN_RULER_WHEEL 1u
#define GUI_RUN_RULER_PRESS 2u
#define GUI_RUN_RULER_DRAG 3u

// The view: the run that it is of, and whether it fits the whole run. Else the microseconds from the start of the run
// to its left edge, and the microseconds across. Then the x of the pointer, -1 off the ruler, and whether the ruler has
// the keys. Then the x where a drag began, and the left edge at that time. Last, the time of the last frame of the fuse
typedef struct
{
    unsigned long long run;
    int fitted;
    unsigned long long from_us;
    unsigned long long span_us;
    int pointed_x;
    int keys;
    int dragged_x;
    unsigned long long dragged_from_us;
    unsigned long long step_ms;
} GuiRunRuler;

// The part of the run that the ruler shows: its left edge, its width and the latest moment of the run. Each is in
// microseconds, and the edge and the moment are from the start
typedef struct
{
    unsigned long long from_us;
    unsigned long long span_us;
    unsigned long long latest_us;
} GuiRunRulerView;

const GuiRunRuler *gui_run_ruler_state(void);
// whether the pane displays a run, which the ruler then shows
int gui_run_ruler_displayed(void);
// the part of the run that the ruler shows at `now_ms`, into `view_out`. 1, or 0 where the pane displays no run
int gui_run_ruler_view(const GuiRunRulerCfg *args);
// the fuse and the ruler drawn in `rect` at `now_ms`, cut to `clip`, at `share` of their colors
void gui_run_ruler_draw(const GuiRunRulerCfg *args);
// what the pointer does at x, y in `rect`: the act `act`, with the wheel's `rows` or the presses in a row in `clicks`.
// 1 where the ruler changed
int gui_run_ruler_pointer(const GuiRunRulerCfg *args);
// the key `name` pressed, or `length` bytes of `text` typed, while the ruler has the keys. 1 where the ruler took them
int gui_run_ruler_key(const GuiRunRulerCfg *args);
int gui_run_ruler_text(const GuiRunRulerCfg *args);
// the ruler has the keys where `keys_on`
void gui_run_ruler_keys_set(const GuiRunRulerCfg *args);
// The time of the next frame of the fuse in milliseconds, 0 for none. The fuse burns while the run goes on, and until
// its flash or its sputter ends. The step takes that time, and gives 1 where a frame is due at `now_ms`
unsigned long long gui_run_ruler_deadline_ms(const GuiRunRulerCfg *args);
int gui_run_ruler_step(const GuiRunRulerCfg *args);

struct GuiRunRulerCfg
{
    unsigned long long now_ms;
    GuiRunRulerView *view_out;
    Raster *raster;
    const Palette *palette;
    Rect rect;
    Rect clip;
    int scale;
    int share;
    unsigned int act;
    int x;
    int y;
    int rows;
    unsigned int clicks;
    const char *name;
    const char *text;
    unsigned long long length;
    int keys_on;
    // whether the pane shows on the screen
    int displayed;
};

typedef struct
{
    const GuiRunRuler *(*state)(void);
    int (*displayed)(void);
    int (*view)(const GuiRunRulerCfg *args);
    void (*draw)(const GuiRunRulerCfg *args);
    int (*pointer)(const GuiRunRulerCfg *args);
    int (*key)(const GuiRunRulerCfg *args);
    int (*text)(const GuiRunRulerCfg *args);
    void (*keys_set)(const GuiRunRulerCfg *args);
    unsigned long long (*deadline_ms)(const GuiRunRulerCfg *args);
    int (*step)(const GuiRunRulerCfg *args);
} GuiRunRulerNs;
EMBED_TABLE_LAYOUT(GuiRunRulerNs, state, displayed, view, draw, pointer, key, text, keys_set, deadline_ms, step);
EMBED_TABLE_STORAGE GuiRunRulerNs gui_run_ruler EMBED_UNUSED = {
    .state = gui_run_ruler_state,
    .displayed = gui_run_ruler_displayed,
    .view = gui_run_ruler_view,
    .draw = gui_run_ruler_draw,
    .pointer = gui_run_ruler_pointer,
    .key = gui_run_ruler_key,
    .text = gui_run_ruler_text,
    .keys_set = gui_run_ruler_keys_set,
    .deadline_ms = gui_run_ruler_deadline_ms,
    .step = gui_run_ruler_step,
};

#endif

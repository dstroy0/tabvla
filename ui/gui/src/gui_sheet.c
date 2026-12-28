// tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
// SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
// gui_sheet.c: the sheet laid out and drawn over the editor, and its input. One walk goes through every part of the
// sheet, from its title to its last row. The draw gives the walk a raster, and the hit gives it a point. Thus the two
// cannot differ on where a part is
#include "gui_sheet.h"

#include "../../cli/src/sheets/sheet.h"
#include "gui_redraw.h"
#include "program/command_line/command_line.h"
#include "text/messages/messages.h"
#include "window/scrollbar.h"

// what a text that does not fit ends in, U+2026
#define SHEET_ELLIPSIS "\xE2\x80\xA6"

// The pixels that the rows scrolled off their top, the sheet that the scroll is for, and the index that the pointer is
// on. Also the height of all the rows and of their view, as the last draw found them. Then whether a press holds the
// scrollbar, and the scrollbar
static struct
{
    unsigned int serial;
    int scroll;
    unsigned int pointed;
    int whole;
    int view;
    int dragged;
    Scrollbar bar;
} s_gui_sheet = {.pointed = GUI_SHEET_AT_REST};

// One walk of the sheet. `work` has the raster and the rectangle. `draws` is 1 for the draw, else the walk looks for
// what is at the point of `work`, and puts it in `found`. `column` is the column of the sheet, and `y` is how far the
// walk came. `palette` is that of the draw, or one with no colors. `clip` bounds what it draws and finds
typedef struct
{
    const WorkCfg *work;
    const Palette *palette;
    const CliSheet *sheet;
    int draws;
    unsigned int found;
    Rect column;
    Rect clip;
    int y;
} SheetWalk;

typedef struct
{
    SheetWalk *walk;
    Rect rect;
    const char *text;
    Color color;
    unsigned int face;
    unsigned int size;
    int right;
    unsigned int index;
    int bright;
    int off;
    const CliSheetRow *row;
    unsigned int at;
} SheetPartCtx;

// `pixels` unscaled at the scale of the frame
static int sheet_scaled(const SheetWalk *walk, int pixels)
{
    return EMBED_CALL(window_frame_pixels.scale, FramePixelsCfg, .pixels = pixels, .scale = walk->work->frame->scale);
}

static unsigned long long sheet_length(const char *text)
{
    return cellul.len(&(CatenaFinitaCfg){.src = text, .cap = POOL_BYTES});
}

// the width in pixels of `text` in the face and the size
EMBED_INLINE int sheet_width(const SheetPartCtx *args)
{
    // a size of a text is far inside an int, and stays positive at any scale
    const unsigned int size = (unsigned int)sheet_scaled(args->walk, (int)args->size);
    return (int)(EMBED_CALL(glyphs_face_size.text_width, GlyphsFaceSizeCfg, .face = args->face, .size = size,
                            .text = args->text, .length = sheet_length(args->text)) +
                 0.5f);
}

// 1 where the point of the walk is in `rect`, inside its clip
EMBED_INLINE int sheet_holds(const SheetPartCtx *args)
{
    const WorkCfg *const work = args->walk->work;
    return EMBED_CALL(
        glass_raster_rect.rect_holds, RasterRectCfg,
        .rect = EMBED_CALL(raster_one.rect_intersect, RasterOneCfg, .one = args->rect, .other = args->walk->clip),
        .x = work->x, .y = work->y);
}

// The bytes of `text` that fit the width of `rect` with an ellipsis after them, all of them where the text fits whole.
// Each step halves the bytes that can be the answer
EMBED_INLINE unsigned long long sheet_fits(const SheetPartCtx *args)
{
    const unsigned long long whole = sheet_length(args->text);
    if (sheet_width(args) <= args->rect.width)
    {
        return whole;
    }
    const unsigned int size = (unsigned int)sheet_scaled(args->walk, (int)args->size);
    const float dots = EMBED_CALL(glyphs_face_size.text_width, GlyphsFaceSizeCfg, .face = args->face, .size = size,
                                  .text = SHEET_ELLIPSIS, .length = sheet_length(SHEET_ELLIPSIS));
    unsigned long long least = 0ULL;
    unsigned long long most = whole;
    while (least < most)
    {
        const unsigned long long middle = (least + most + 1ULL) / 2ULL;
        const float width = EMBED_CALL(glyphs_face_size.text_width, GlyphsFaceSizeCfg, .face = args->face, .size = size,
                                       .text = args->text, .length = middle);
        const int fits = (width + dots) <= (float)args->rect.width;
        least = fits ? middle : least;
        most = fits ? most : (middle - 1ULL);
    }
    // a cut goes before a byte that continues a character
    while ((least != 0ULL) && (((unsigned char)args->text[least] & 0xC0u) == 0x80u))
    {
        least -= 1ULL;
    }
    return least;
}

// `text` drawn in `rect`, its baseline centered there, from the left of it or against its `right` side. A text wider
// than `rect` ends in an ellipsis. The x after it, or the left of `rect` with no draw
EMBED_INLINE int sheet_text(const SheetPartCtx *args)
{
    const SheetWalk *const walk = args->walk;
    if (!walk->draws || (args->text[0] == '\0'))
    {
        return args->rect.x;
    }
    const unsigned int size = (unsigned int)sheet_scaled(walk, (int)args->size);
    const int width = args->right ? sheet_width(args) : 0;
    const int x = args->right ? ((args->rect.x + args->rect.width) - width) : args->rect.x;
    const unsigned long long length = sheet_fits(args);
    GlyphsFaceSizeCfg drawn = {
        .raster = walk->work->raster,
        .face = args->face,
        .size = size,
        .x_f32 = (float)((x > args->rect.x) ? x : args->rect.x),
        .y = EMBED_CALL(glyphs_face.baseline, GlyphsFaceCfg, .face = args->face, .size = size, .top = args->rect.y,
                        .pixel_height = args->rect.height),
        .text = args->text,
        .length = length,
        .color = args->color,
        .clip = EMBED_CALL(raster_one.rect_intersect, RasterOneCfg, .one = args->rect, .other = walk->clip)};
    float after = glyphs_face_size.text_draw(&drawn);
    if (length != sheet_length(args->text))
    {
        drawn.x_f32 = after;
        drawn.text = SHEET_ELLIPSIS;
        drawn.length = sheet_length(SHEET_ELLIPSIS);
        after = glyphs_face_size.text_draw(&drawn);
    }
    return (int)(after + 0.5f);
}

// `rect` filled with `color`
EMBED_INLINE void sheet_fill(const SheetPartCtx *args)
{
    if (args->walk->draws)
    {
        EMBED_CALL(
            raster_rect_color.fill, RasterRectColorCfg, .raster = args->walk->work->raster,
            .rect = EMBED_CALL(raster_one.rect_intersect, RasterOneCfg, .one = args->rect, .other = args->walk->clip),
            .color = args->color);
    }
}

// 1 where all of `rect` is inside the clip of the walk
EMBED_INLINE int sheet_whole(const SheetPartCtx *args)
{
    const Rect clip = args->walk->clip;
    return (args->rect.y >= clip.y) && ((args->rect.y + args->rect.height) <= (clip.y + clip.height));
}

// A box with round corners: its line in `color`, and `inside` in it. A box that the clip cuts has square corners, since
// the round of a corner takes no clip
EMBED_INLINE void sheet_box(const SheetPartCtx *args, Color inside, int radius)
{
    SheetWalk *const walk = args->walk;
    if (!walk->draws)
    {
        return;
    }
    const int one = sheet_scaled(walk, 1);
    const Rect rect = args->rect;
    const Rect inner = {rect.x + one, rect.y + one, rect.width - (2 * one), rect.height - (2 * one)};
    if (!sheet_whole(args))
    {
        EMBED_CALL(sheet_fill, SheetPartCtx, .walk = walk, .rect = rect, .color = args->color);
        EMBED_CALL(sheet_fill, SheetPartCtx, .walk = walk, .rect = inner, .color = inside);
        return;
    }
    // a radius is a few pixels, and positive at any scale
    const unsigned int round = (unsigned int)sheet_scaled(walk, radius);
    const unsigned int corners =
        RASTER_CORNER_TOP_LEFT | RASTER_CORNER_TOP_RIGHT | RASTER_CORNER_BOTTOM_LEFT | RASTER_CORNER_BOTTOM_RIGHT;
    EMBED_CALL(raster_rect_color.round, RasterRectColorCfg, .raster = walk->work->raster, .rect = rect,
               .color = args->color, .radius = round, .corners = corners);
    EMBED_CALL(raster_rect_color.round, RasterRectColorCfg, .raster = walk->work->raster, .rect = inner,
               .color = inside, .radius = (round > 1u) ? (round - 1u) : round, .corners = corners);
}

// A button with the label `text` at `index`, its right end at `right` where that is not 0, else its left at the x of
// `rect`. Its line brightens under the pointer, and a `bright` button has the color of the signal. The x past the
// button, or the x of its left where it goes by its right end
EMBED_INLINE int sheet_button(const SheetPartCtx *args)
{
    SheetWalk *const walk = args->walk;
    const Palette *const palette = walk->palette;
    const int width = EMBED_CALL(sheet_width, SheetPartCtx, .walk = walk, .text = args->text, .face = FACE_HEAD,
                                 .size = GUI_SHEET_NOTE_SIZE) +
                      (2 * sheet_scaled(walk, GUI_SHEET_BUTTON_PAD));
    const int height = sheet_scaled(walk, GUI_SHEET_BUTTON);
    const Rect rect = {(args->right != 0) ? (args->right - width) : args->rect.x,
                       args->rect.y + ((args->rect.height - height) / 2), width, height};
    if (walk->draws)
    {
        const int pointed = !args->off && (s_gui_sheet.pointed == args->index);
        const Color line = (pointed || args->bright) ? palette->signal : palette->button_line;
        sheet_box(&(SheetPartCtx){.walk = walk, .rect = rect, .color = line},
                  args->bright ? palette->selection : palette->surface, GUI_SHEET_RADIUS);
        const int inset = sheet_scaled(walk, GUI_SHEET_BUTTON_PAD);
        (void)EMBED_CALL(sheet_text, SheetPartCtx, .walk = walk,
                         .rect = (Rect){rect.x + inset, rect.y, width - inset, height}, .text = args->text,
                         .color = args->off ? palette->text_3 : palette->text, .face = FACE_HEAD,
                         .size = GUI_SHEET_NOTE_SIZE);
    }
    else if (!args->off && EMBED_CALL(sheet_holds, SheetPartCtx, .walk = walk, .rect = rect))
    {
        walk->found = args->index;
    }
    return (args->right != 0) ? rect.x : (rect.x + width);
}

// The field `at` of the sheet in `rect`. It shows its text, or its hint while it is empty. The caret shows where it has
// the keys
EMBED_INLINE void sheet_field(const SheetPartCtx *args)
{
    SheetWalk *const walk = args->walk;
    const Palette *const palette = walk->palette;
    const CliSheetField *const field = &walk->sheet->field[args->at];
    if (!walk->draws)
    {
        walk->found = EMBED_CALL(sheet_holds, SheetPartCtx, .walk = walk, .rect = args->rect)
                          ? (GUI_SHEET_AT_FIELD + args->at)
                          : walk->found;
        return;
    }
    const int keys = walk->sheet->focused == args->at;
    sheet_box(&(SheetPartCtx){.walk = walk, .rect = args->rect, .color = keys ? palette->signal : palette->widget_line},
              palette->well, GUI_SHEET_RADIUS);
    const int inset = sheet_scaled(walk, GUI_SHEET_GAP);
    Rect inside = {args->rect.x + inset, args->rect.y, args->rect.width - (2 * inset), args->rect.height};
    const int empty = field->length == 0ULL;
    // a text wider than its field shows its end, where the caret is
    const int width = EMBED_CALL(sheet_width, SheetPartCtx, .walk = walk, .text = field->text, .face = FACE_HEAD,
                                 .size = GUI_SHEET_NAME_SIZE);
    const int over = width > inside.width;
    const char *const hint = (field->hint[0] != '\0') ? command_line_message(field->hint) : "";
    const Rect clip = walk->clip;
    walk->clip = EMBED_CALL(raster_one.rect_intersect, RasterOneCfg, .one = inside, .other = clip);
    // the hint of an empty field starts past the caret
    const int start = inside.x + (empty ? sheet_scaled(walk, 4) : 0);
    const Rect text = {over ? ((inside.x + inside.width) - width) : start, inside.y, over ? width : inside.width,
                       inside.height};
    const int after =
        EMBED_CALL(sheet_text, SheetPartCtx, .walk = walk, .rect = text, .text = empty ? hint : field->text,
                   .color = empty ? palette->text_3 : palette->text, .face = FACE_HEAD, .size = GUI_SHEET_NAME_SIZE);
    walk->clip = clip;
    if (keys)
    {
        const int one = sheet_scaled(walk, 1);
        const int tall = sheet_scaled(walk, (int)GUI_SHEET_NAME_SIZE + 4);
        EMBED_CALL(sheet_fill, SheetPartCtx, .walk = walk,
                   .rect = (Rect){empty ? inside.x : after, inside.y + ((inside.height - tall) / 2), 2 * one, tall},
                   .color = palette->caret);
    }
}

// the title with the close at its right, the sentence under it, and the buttons
static void walk_head(SheetWalk *walk)
{
    const CliSheet *const sheet = walk->sheet;
    const Palette *const palette = walk->palette;
    const int title = sheet_scaled(walk, GUI_SHEET_TITLE);
    const Rect head = {walk->column.x, walk->y, walk->column.width, title};
    (void)EMBED_CALL(sheet_text, SheetPartCtx, .walk = walk, .rect = head, .text = command_line_message(sheet->title),
                     .color = palette->text, .face = FACE_HEAD_BOLD, .size = GUI_SHEET_TITLE_SIZE);
    const Rect close = {(head.x + head.width) - title, head.y, title, title};
    if (walk->draws)
    {
        const int side = sheet_scaled(walk, 5);
        // the right end of the mark is on the right side of the column
        const int x = (close.x + title) - (side + sheet_scaled(walk, 1));
        const int y = close.y + (title / 2);
        const Color color = (s_gui_sheet.pointed == GUI_SHEET_AT_CLOSE) ? palette->text : palette->text_2;
        for (int way = -1; way <= 1; way += 2)
        {
            EMBED_CALL(raster_color_x_0.line, RasterColorX0Cfg, .raster = walk->work->raster, .x0 = x - side,
                       .y0 = y - (way * side), .x1 = x + side, .y1 = y + (way * side), .color = color,
                       .clip = walk->clip);
        }
    }
    else if (EMBED_CALL(sheet_holds, SheetPartCtx, .walk = walk, .rect = close))
    {
        walk->found = GUI_SHEET_AT_CLOSE;
    }
    walk->y += title;
    const char *const line = ((sheet->line[0] == '\0') && sheet->working && (sheet->kind == CLI_SHEET_TOOLCHAINS))
                                 ? command_line_message("sheet.working")
                                 : sheet->line;
    if (line[0] != '\0')
    {
        const int height = sheet_scaled(walk, 22);
        (void)EMBED_CALL(sheet_text, SheetPartCtx, .walk = walk,
                         .rect = (Rect){walk->column.x, walk->y, walk->column.width, height}, .text = line,
                         .color = palette->text_2, .face = FACE_HEAD, .size = GUI_SHEET_NOTE_SIZE);
        walk->y += height;
    }
    walk->y += sheet_scaled(walk, GUI_SHEET_GAP);
}

// the buttons of the sheet in one line, the first of them bright in a form
static void walk_buttons(SheetWalk *walk, int form)
{
    const int height = sheet_scaled(walk, GUI_SHEET_BUTTON);
    int x = walk->column.x;
    for (unsigned int at = 0u; at < CLI_SHEET_HEAD_ACTS; at += 1u)
    {
        if (walk->sheet->head[at] == CLI_SHEET_ACT_NONE)
        {
            continue;
        }
        x = EMBED_CALL(sheet_button, SheetPartCtx, .walk = walk, .rect = (Rect){x, walk->y, 0, height},
                       .text = command_line_message(cli_sheet_label(walk->sheet->head[at])),
                       .index = GUI_SHEET_AT_HEAD + at, .bright = form && (at == 0u),
                       .off = walk->sheet->cloning && (at == 0u)) +
            sheet_scaled(walk, GUI_SHEET_GAP);
    }
    walk->y += height + sheet_scaled(walk, GUI_SHEET_GAP);
}

// a field of a form, with its label at its left
static void walk_labeled(SheetWalk *walk, unsigned int at)
{
    const int height = sheet_scaled(walk, GUI_SHEET_FIELD);
    const int label = sheet_scaled(walk, GUI_SHEET_LABEL);
    const Rect line = {walk->column.x, walk->y, walk->column.width, height};
    (void)EMBED_CALL(sheet_text, SheetPartCtx, .walk = walk, .rect = (Rect){line.x, line.y, label, height},
                     .text = command_line_message(walk->sheet->field[at].label), .color = walk->palette->text_2,
                     .face = FACE_HEAD, .size = GUI_SHEET_NAME_SIZE);
    EMBED_CALL(sheet_field, SheetPartCtx, .walk = walk, .at = at,
               .rect = (Rect){line.x + label, line.y, line.width - label, height});
    walk->y += height + sheet_scaled(walk, GUI_SHEET_GAP);
}

// A choice of the folder of the clone: a round mark and its label. The mark of the choice in force is full
EMBED_INLINE void walk_choice(const SheetPartCtx *args)
{
    SheetWalk *const walk = args->walk;
    const Palette *const palette = walk->palette;
    const int height = sheet_scaled(walk, GUI_SHEET_CHOICE);
    const int side = sheet_scaled(walk, GUI_SHEET_MARK);
    const int label = sheet_scaled(walk, GUI_SHEET_LABEL);
    const Rect line = {walk->column.x + label, walk->y, walk->column.width - label, height};
    const Rect mark = {line.x, line.y + ((height - side) / 2), side, side};
    const int pointed = !args->off && (s_gui_sheet.pointed == args->index);
    sheet_box(&(SheetPartCtx){.walk = walk,
                              .rect = mark,
                              .color = (args->bright || pointed) ? palette->signal : palette->widget_line},
              palette->well, GUI_SHEET_MARK / 2);
    if (args->bright)
    {
        const int inset = sheet_scaled(walk, 4);
        sheet_box(
            &(SheetPartCtx){.walk = walk,
                            .rect = (Rect){mark.x + inset, mark.y + inset, side - (2 * inset), side - (2 * inset)},
                            .color = palette->signal},
            palette->signal, (GUI_SHEET_MARK / 2) - 4);
    }
    const int text = side + sheet_scaled(walk, GUI_SHEET_GAP);
    (void)EMBED_CALL(sheet_text, SheetPartCtx, .walk = walk,
                     .rect = (Rect){line.x + text, line.y, line.width - text, height}, .text = args->text,
                     .color = args->off ? palette->text_3 : palette->text, .face = FACE_HEAD,
                     .size = GUI_SHEET_NAME_SIZE);
    if (!walk->draws && !args->off && EMBED_CALL(sheet_holds, SheetPartCtx, .walk = walk, .rect = line))
    {
        walk->found = args->index;
    }
    walk->y += height;
}

// the bar of the clone: how far git is, and what it does
static void walk_progress(SheetWalk *walk)
{
    const CliSheet *const sheet = walk->sheet;
    const Palette *const palette = walk->palette;
    const int height = sheet_scaled(walk, 6);
    const Rect track = {walk->column.x, walk->y + sheet_scaled(walk, GUI_SHEET_GAP), walk->column.width, height};
    EMBED_CALL(sheet_fill, SheetPartCtx, .walk = walk, .rect = track, .color = palette->widget_line);
    // the percent is at most 100
    EMBED_CALL(sheet_fill, SheetPartCtx, .walk = walk,
               .rect = (Rect){track.x, track.y, (track.width * (int)sheet->percent) / 100, height},
               .color = palette->signal);
    char text[CLI_SHEET_NOTE];
    VerbaLinea line = {text, EMBED_SIZEOF(text), 0ULL};
    mmgr_line_put(&line, (sheet->stage[0] != '\0') ? command_line_message(sheet->stage) : "");
    // the time before git counts has no percent
    if (sheet->percent != 0u)
    {
        mmgr_line_put(&line, ": ");
        mmgr_line_decimal(&line, sheet->percent, 1u);
        mmgr_line_ch(&line, '%');
    }
    text[mmgr_line_finish(&line)] = '\0';
    const int words = sheet_scaled(walk, 24);
    (void)EMBED_CALL(sheet_text, SheetPartCtx, .walk = walk,
                     .rect = (Rect){track.x, track.y + height, track.width, words}, .text = text,
                     .color = palette->text_2, .face = FACE_HEAD, .size = GUI_SHEET_NOTE_SIZE);
    walk->y = track.y + height + words;
}

// Clone Repository under its title: the address, the choice of the folder with its field, the progress, the buttons
static void walk_clone(SheetWalk *walk)
{
    const CliSheet *const sheet = walk->sheet;
    walk_labeled(walk, 0u);
    (void)EMBED_CALL(sheet_text, SheetPartCtx, .walk = walk,
                     .rect = (Rect){walk->column.x, walk->y, sheet_scaled(walk, GUI_SHEET_LABEL),
                                    sheet_scaled(walk, GUI_SHEET_CHOICE)},
                     .text = command_line_message(sheet->field[1].label), .color = walk->palette->text_2,
                     .face = FACE_HEAD, .size = GUI_SHEET_NAME_SIZE);
    EMBED_CALL(walk_choice, SheetPartCtx, .walk = walk, .text = command_line_message("sheet.beside"),
               .index = GUI_SHEET_AT_BESIDE, .bright = !sheet->elsewhere, .off = command_line_root() == EMBED_NULL);
    EMBED_CALL(walk_choice, SheetPartCtx, .walk = walk, .text = command_line_message("sheet.elsewhere"),
               .index = GUI_SHEET_AT_ELSEWHERE, .bright = sheet->elsewhere);
    walk->y += sheet_scaled(walk, GUI_SHEET_GAP) / 2;
    if (sheet->elsewhere)
    {
        const int height = sheet_scaled(walk, GUI_SHEET_FIELD);
        const int label = sheet_scaled(walk, GUI_SHEET_LABEL);
        const int left = EMBED_CALL(sheet_button, SheetPartCtx, .walk = walk, .rect = (Rect){0, walk->y, 0, height},
                                    .text = command_line_message("sheet.choose-folder"), .index = GUI_SHEET_AT_FOLDER,
                                    .right = walk->column.x + walk->column.width);
        EMBED_CALL(sheet_field, SheetPartCtx, .walk = walk, .at = 1u,
                   .rect = (Rect){walk->column.x + label, walk->y,
                                  (left - sheet_scaled(walk, GUI_SHEET_GAP)) - (walk->column.x + label), height});
        walk->y += height + sheet_scaled(walk, GUI_SHEET_GAP);
    }
    if (sheet->cloning)
    {
        walk_progress(walk);
    }
    walk->y += sheet_scaled(walk, GUI_SHEET_GAP);
    walk_buttons(walk, 1);
}

// The mark at the left of an item. A toolchain has a round one, in the color of what the search found. A plugin has its
// switch
EMBED_INLINE void walk_mark(const SheetPartCtx *args)
{
    SheetWalk *const walk = args->walk;
    const Palette *const palette = walk->palette;
    const int side = sheet_scaled(walk, GUI_SHEET_MARK);
    const Rect mark = {args->rect.x, args->rect.y + ((args->rect.height - side) / 2), side, side};
    const unsigned int kind = args->row->mark;
    if ((kind == CLI_SHEET_MARK_ON) || (kind == CLI_SHEET_MARK_OFF))
    {
        const int on = kind == CLI_SHEET_MARK_ON;
        const int pointed = s_gui_sheet.pointed == args->index;
        sheet_box(&(SheetPartCtx){.walk = walk,
                                  .rect = mark,
                                  .color = (on || pointed) ? palette->signal : palette->widget_line},
                  on ? palette->signal : palette->well, 3);
        if (on && walk->draws)
        {
            // the tick in hundredths of the side, drawn once for each pixel of its thickness
            static const int s_tick[3][2] = {{22, 48}, {42, 68}, {78, 26}};
            for (int thick = 0; thick < sheet_scaled(walk, 2); thick += 1)
            {
                for (unsigned int leg = 0u; leg < 2u; leg += 1u)
                {
                    EMBED_CALL(raster_color_x_0.line, RasterColorX0Cfg, .raster = walk->work->raster,
                               .x0 = mark.x + ((side * s_tick[leg][0]) / 100),
                               .y0 = mark.y + ((side * s_tick[leg][1]) / 100) + thick,
                               .x1 = mark.x + ((side * s_tick[leg + 1u][0]) / 100),
                               .y1 = mark.y + ((side * s_tick[leg + 1u][1]) / 100) + thick, .color = palette->well,
                               .clip = walk->clip);
                }
            }
        }
    }
    else
    {
        const int dot = sheet_scaled(walk, 8);
        const int inset = (side - dot) / 2;
        const Color missing = (kind == CLI_SHEET_MARK_MISSING) ? palette->text_3 : palette->match_on;
        const Color color = (kind == CLI_SHEET_MARK_GOOD) ? palette->signal : missing;
        // a plugin that does not read has a fault, which the color of a failure marks
        const Color shown = (walk->sheet->kind == CLI_SHEET_PLUGINS) ? palette->fail : color;
        sheet_box(
            &(SheetPartCtx){.walk = walk, .rect = (Rect){mark.x + inset, mark.y + inset, dot, dot}, .color = shown},
            (kind == CLI_SHEET_MARK_MISSING) && (walk->sheet->kind != CLI_SHEET_PLUGINS) ? palette->editor_background
                                                                                         : shown,
            4);
    }
}

// An item: its mark, and its name with the note under it. Then its state with the detail under that, and its buttons
// at the right
EMBED_INLINE void walk_item(const SheetPartCtx *args)
{
    SheetWalk *const walk = args->walk;
    const Palette *const palette = walk->palette;
    const CliSheetRow *const row = args->row;
    const Rect rect = args->rect;
    const int gap = sheet_scaled(walk, GUI_SHEET_GAP);
    const unsigned int first = args->at * GUI_SHEET_ROW_CONTROLS;
    const int switches = walk->sheet->kind == CLI_SHEET_PLUGINS;
    int right = rect.x + rect.width;
    for (unsigned int at = CLI_SHEET_ROW_ACTS; at > 0u; at -= 1u)
    {
        if (row->act[at - 1u] != CLI_SHEET_ACT_NONE)
        {
            right = EMBED_CALL(sheet_button, SheetPartCtx, .walk = walk, .rect = rect,
                               .text = command_line_message(cli_sheet_label(row->act[at - 1u])),
                               .index = first + (at - 1u), .right = right) -
                    gap;
        }
    }
    EMBED_CALL(walk_mark, SheetPartCtx, .walk = walk, .rect = rect, .row = row, .index = first + GUI_SHEET_AT_SWITCH);
    const int inset = sheet_scaled(walk, GUI_SHEET_MARK) + (gap + (gap / 2));
    if (!walk->draws)
    {
        // the name of a plugin turns its switch as the switch does
        const Rect name = {rect.x, rect.y, rect.width / 3, rect.height};
        if (switches && EMBED_CALL(sheet_holds, SheetPartCtx, .walk = walk, .rect = name))
        {
            walk->found = first + GUI_SHEET_AT_SWITCH;
        }
        return;
    }
    const int off = row->mark == CLI_SHEET_MARK_OFF;
    const int half = (rect.height - (gap / 2)) / 2;
    const int middle = rect.x + ((rect.width * 2) / 5);
    const Rect name = {rect.x + inset, rect.y + (gap / 4), (middle - gap) - (rect.x + inset), half};
    const Rect note = {name.x, name.y + half, name.width, half};
    const Rect state = {middle, name.y, right - middle, half};
    const Rect detail = {middle, note.y, state.width, half};
    (void)EMBED_CALL(sheet_text, SheetPartCtx, .walk = walk, .rect = name, .text = row->title,
                     .color = off ? palette->text_3 : palette->text, .face = FACE_HEAD_BOLD,
                     .size = GUI_SHEET_NAME_SIZE);
    (void)EMBED_CALL(sheet_text, SheetPartCtx, .walk = walk, .rect = note, .text = row->note, .color = palette->text_2,
                     .face = FACE_HEAD, .size = GUI_SHEET_NOTE_SIZE);
    const int after =
        EMBED_CALL(sheet_text, SheetPartCtx, .walk = walk, .rect = state, .text = row->state,
                   .color = off ? palette->text_3 : palette->text, .face = FACE_HEAD, .size = GUI_SHEET_NOTE_SIZE);
    if (row->struck[0] != '\0')
    {
        const int x = (row->state[0] != '\0') ? (after + gap) : state.x;
        const int end = EMBED_CALL(sheet_text, SheetPartCtx, .walk = walk,
                                   .rect = (Rect){x, state.y, (state.x + state.width) - x, half}, .text = row->struck,
                                   .color = palette->text_3, .face = FACE_HEAD, .size = GUI_SHEET_NOTE_SIZE);
        EMBED_CALL(sheet_fill, SheetPartCtx, .walk = walk,
                   .rect = (Rect){x, state.y + (half / 2), end - x, sheet_scaled(walk, 1)}, .color = palette->text_3);
    }
    (void)EMBED_CALL(sheet_text, SheetPartCtx, .walk = walk, .rect = detail, .text = row->detail,
                     .color = off ? palette->text_3 : palette->text_2, .face = FACE_HEAD, .size = GUI_SHEET_NOTE_SIZE);
    EMBED_CALL(sheet_fill, SheetPartCtx, .walk = walk,
               .rect =
                   (Rect){rect.x, (rect.y + rect.height) - sheet_scaled(walk, 1), rect.width, sheet_scaled(walk, 1)},
               .color = palette->table_line);
}

// the rows of a list under its search, scrolled, with the scrollbar at their right
static void walk_rows(SheetWalk *walk)
{
    const WorkCfg *const work = walk->work;
    const Rect sheet = work->rect;
    const int bar = sheet_scaled(walk, SCROLLBAR_WIDTH);
    const Rect view = {walk->column.x, walk->y, walk->column.width, (sheet.y + sheet.height) - walk->y};
    const int group = sheet_scaled(walk, GUI_SHEET_GROUP);
    const int item = sheet_scaled(walk, GUI_SHEET_ITEM);
    int whole = sheet_scaled(walk, GUI_SHEET_PAD);
    for (unsigned int at = 0u; at < walk->sheet->count; at += 1u)
    {
        whole += (cli_sheet_row(at)->kind == CLI_SHEET_ROW_GROUP) ? group : item;
    }
    s_gui_sheet.whole = whole;
    s_gui_sheet.view = view.height;
    const int most = (whole > view.height) ? (whole - view.height) : 0;
    s_gui_sheet.scroll = (s_gui_sheet.scroll > most) ? most : s_gui_sheet.scroll;
    walk->clip = EMBED_CALL(raster_one.rect_intersect, RasterOneCfg, .one = view, .other = sheet);
    int y = view.y - s_gui_sheet.scroll;
    for (unsigned int at = 0u; at < walk->sheet->count; at += 1u)
    {
        const CliSheetRow *const row = cli_sheet_row(at);
        const int height = (row->kind == CLI_SHEET_ROW_GROUP) ? group : item;
        const Rect rect = {view.x, y, view.width, height};
        y += height;
        if ((y <= view.y) || (rect.y >= (view.y + view.height)))
        {
            continue;
        }
        if (row->kind != CLI_SHEET_ROW_GROUP)
        {
            EMBED_CALL(walk_item, SheetPartCtx, .walk = walk, .rect = rect, .row = row, .at = at);
            continue;
        }
        (void)EMBED_CALL(sheet_text, SheetPartCtx, .walk = walk, .rect = rect, .text = row->title,
                         .color = walk->palette->signal, .face = FACE_HEAD_BOLD, .size = GUI_SHEET_NAME_SIZE);
        if (row->act[0] != CLI_SHEET_ACT_NONE)
        {
            (void)EMBED_CALL(sheet_button, SheetPartCtx, .walk = walk, .rect = rect,
                             .text = command_line_message(cli_sheet_label(row->act[0])),
                             .index = at * GUI_SHEET_ROW_CONTROLS, .right = rect.x + rect.width);
        }
    }
    walk->clip = sheet;
    const Rect rail = {(sheet.x + sheet.width) - (bar + sheet_scaled(walk, SCROLLBAR_STANDOFF)), view.y, bar,
                       view.height};
    EMBED_CALL(window_scrollbar.layout, ScrollbarCfg, .bar = &s_gui_sheet.bar, .rect = rail, .across = 0,
               .scale = work->frame->scale);
    if (walk->draws)
    {
        // the pixels of the rows are positive
        EMBED_CALL(window_scrollbar.draw, ScrollbarCfg, .bar_read = &s_gui_sheet.bar, .raster = work->raster,
                   .palette = work->palette, .total = (unsigned long long)whole,
                   .displayed = (unsigned long long)view.height, .first = (unsigned long long)s_gui_sheet.scroll);
    }
    else if ((most != 0) && EMBED_CALL(sheet_holds, SheetPartCtx, .walk = walk, .rect = rail))
    {
        walk->found = GUI_SHEET_AT_BAR;
    }
}

// The whole sheet walked, for its draw or for the point of `args`. Returns the index at the point
static unsigned int sheet_walked(const WorkCfg *args, int draws)
{
    // the host gives a palette to a draw alone, and a search for a point draws nothing
    static const Palette s_colorless;
    SheetWalk walk = {.work = args,
                      .palette = draws ? args->palette : &s_colorless,
                      .sheet = cli_sheet(),
                      .draws = draws,
                      .found = GUI_SHEET_AT_REST};
    if (walk.sheet->serial != s_gui_sheet.serial)
    {
        s_gui_sheet.serial = walk.sheet->serial;
        s_gui_sheet.scroll = 0;
        s_gui_sheet.pointed = GUI_SHEET_AT_REST;
    }
    const int list = (walk.sheet->kind == CLI_SHEET_PLUGINS) || (walk.sheet->kind == CLI_SHEET_TOOLCHAINS);
    const int pad = sheet_scaled(&walk, GUI_SHEET_PAD);
    const int most = sheet_scaled(&walk, list ? GUI_SHEET_WIDTH : ((GUI_SHEET_WIDTH * 3) / 5));
    const int room = args->rect.width - (2 * pad);
    const int width = (room < most) ? room : most;
    walk.column = (Rect){args->rect.x + ((args->rect.width - width) / 2), args->rect.y, width, args->rect.height};
    walk.clip = args->rect;
    walk.y = args->rect.y + (pad / 2);
    walk_head(&walk);
    if (walk.sheet->kind == CLI_SHEET_CLONE)
    {
        walk_clone(&walk);
    }
    else if (list)
    {
        walk_buttons(&walk, 0);
        const int height = sheet_scaled(&walk, GUI_SHEET_FIELD);
        EMBED_CALL(sheet_field, SheetPartCtx, .walk = &walk, .at = 0u,
                   .rect = (Rect){walk.column.x, walk.y, walk.column.width, height});
        walk.y += height + sheet_scaled(&walk, GUI_SHEET_GAP);
        walk_rows(&walk);
    }
    else
    {
        for (unsigned int at = 0u; at < walk.sheet->fields; at += 1u)
        {
            walk_labeled(&walk, at);
        }
        walk.y += sheet_scaled(&walk, GUI_SHEET_GAP);
        walk_buttons(&walk, 1);
    }
    return walk.found;
}

static void sheet_draw(const WorkCfg *args)
{
    EMBED_CALL(raster_rect_color.fill, RasterRectColorCfg, .raster = args->raster, .rect = args->rect,
               .color = args->palette->editor_background);
    (void)sheet_walked(args, 1);
}

static int sheet_hit(const WorkCfg *args)
{
    if (!EMBED_CALL(glass_raster_rect.rect_holds, RasterRectCfg, .rect = args->rect, .x = args->x, .y = args->y))
    {
        return 0;
    }
    *args->index_out = sheet_walked(args, 0);
    return 1;
}

// the scroll by the scrollbar, with the pointer at the y of `args`
static void sheet_bar_moved(const WorkCfg *args)
{
    unsigned long long first = 0ULL;
    EMBED_CALL(window_scrollbar.first_at, ScrollbarCfg, .bar_read = &s_gui_sheet.bar, .x = args->x, .y = args->y,
               .total = (unsigned long long)s_gui_sheet.whole, .displayed = (unsigned long long)s_gui_sheet.view,
               .first_out = &first);
    // the pixels of the rows are far inside an int
    s_gui_sheet.scroll = (int)first;
    gui_redraw.owe();
}

// The answer of an act done. It can close the view, or run the command that the act names
static unsigned int sheet_acted(const WorkCfg *args, unsigned int answer)
{
    if ((answer == CLI_SHEET_COMMAND) && (args->command_run != EMBED_NULL))
    {
        unsigned int count = 0u;
        const char *const *const words = cli_sheet_words(&count);
        (void)args->command_run(args->context, words[0], words + 1, count - 1u);
    }
    gui_redraw.owe();
    return (answer == CLI_SHEET_CLOSES) ? WORK_CLOSES : WORK_TAKEN;
}

static unsigned int sheet_press(const WorkCfg *args)
{
    const CliSheet *const sheet = cli_sheet();
    const unsigned int index = args->index;
    CliSheetCfg act = {.act = CLI_SHEET_ACT_NONE};
    if (index < GUI_SHEET_AT_HEAD)
    {
        act.row = index / GUI_SHEET_ROW_CONTROLS;
        const unsigned int control = index % GUI_SHEET_ROW_CONTROLS;
        const CliSheetRow *const row = cli_sheet_row(act.row);
        const unsigned int own = ((row != EMBED_NULL) && (control < CLI_SHEET_ROW_ACTS)) ? row->act[control] : 0u;
        act.act = (control == GUI_SHEET_AT_SWITCH) ? CLI_SHEET_ACT_SWITCH : own;
    }
    else if (index < GUI_SHEET_AT_FIELD)
    {
        act.act = sheet->head[(index - GUI_SHEET_AT_HEAD) % CLI_SHEET_HEAD_ACTS];
    }
    else if (index < GUI_SHEET_AT_BESIDE)
    {
        EMBED_CALL(cli_sheet_table.focus, CliSheetCfg, .at = index - GUI_SHEET_AT_FIELD);
    }
    else if (index == GUI_SHEET_AT_BAR)
    {
        s_gui_sheet.dragged = 1;
        sheet_bar_moved(args);
    }
    else if (index == GUI_SHEET_AT_CLOSE)
    {
        gui_redraw.owe();
        return WORK_CLOSES;
    }
    else if (index != GUI_SHEET_AT_REST)
    {
        const unsigned int choice = (index == GUI_SHEET_AT_BESIDE) ? CLI_SHEET_ACT_BESIDE : CLI_SHEET_ACT_ELSEWHERE;
        act.act = (index == GUI_SHEET_AT_FOLDER) ? CLI_SHEET_ACT_CHOOSE : choice;
    }
    return sheet_acted(args, cli_sheet_table.act(&act));
}

static unsigned int sheet_wheel(const WorkCfg *args)
{
    // a row of the wheel is a third of an item. The next walk bounds the scroll at the last row
    const int row = EMBED_CALL(window_frame_pixels.scale, FramePixelsCfg, .pixels = GUI_SHEET_ITEM / 3,
                               .scale = args->frame->scale);
    s_gui_sheet.scroll += args->rows * row;
    s_gui_sheet.scroll = (s_gui_sheet.scroll < 0) ? 0 : s_gui_sheet.scroll;
    gui_redraw.owe();
    return WORK_TAKEN;
}

static unsigned int sheet_key(const WorkCfg *args)
{
    return sheet_acted(args, EMBED_CALL(cli_sheet_table.key, CliSheetCfg, .name = args->name));
}

static unsigned int sheet_typed(const WorkCfg *args)
{
    EMBED_CALL(cli_sheet_table.typed, CliSheetCfg, .text = args->text, .length = args->length);
    gui_redraw.owe();
    return WORK_TAKEN;
}

// a press that holds moves the scrollbar alone, and only from a press on it
static unsigned int sheet_moved(const WorkCfg *args)
{
    if (s_gui_sheet.dragged)
    {
        sheet_bar_moved(args);
    }
    return WORK_TAKEN;
}

static void sheet_released(const WorkCfg *args)
{
    (void)args;
    s_gui_sheet.dragged = 0;
}

static void sheet_pointed(const WorkCfg *args)
{
    const int inside =
        EMBED_CALL(glass_raster_rect.rect_holds, RasterRectCfg, .rect = args->rect, .x = args->x, .y = args->y);
    const unsigned int index = inside ? sheet_walked(args, 0) : GUI_SHEET_AT_REST;
    if (index != s_gui_sheet.pointed)
    {
        s_gui_sheet.pointed = index;
        gui_redraw.owe();
    }
}

static void sheet_closed(const WorkCfg *args)
{
    (void)args;
    cli_sheet_closed();
}

static const WorkTable s_work_table = {
    .name = "sheet",
    .draw = sheet_draw,
    .hit = sheet_hit,
    .press = sheet_press,
    .wheel = sheet_wheel,
    .key = sheet_key,
    .text = sheet_typed,
    .close = sheet_closed,
    .moved = sheet_moved,
    .released = sheet_released,
    .pointed = sheet_pointed,
};

const WorkTable *gui_sheet_work_table(void)
{
    return &s_work_table;
}

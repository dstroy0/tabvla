// tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
// SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
// document_calls.h: the calls of the store of the texts open in the editors, and of the walk that colors them, with
// their tables. The records that they take are in document.h. The calls are in document_store.c and document_branch*.c
#ifndef DOCUMENT_CALLS_H
#define DOCUMENT_CALLS_H
#include "embed_dispatch_layout.h"
#include "text/document/document.h"

// `size` bytes of `text`, stored under `key` in place of what the store had there, with its shape into `shape`. The
// return is 1, or 0 where the store holds no more texts (document_store.c)
int document_store(const DocumentTextCfg *args);
// the text under `key`, let go
void document_release(const DocumentCfg *args);
// whether the read of the text stored under `key` found its lines ending in a carriage return and a newline
int document_crlf(const DocumentCfg *args);
// whether the store holds a text under `key`, with its shape into `shape`
int document_shape(const DocumentTextCfg *args);
// The marks of the text stored under `key` read into `marks` as one job of the store. 1, or 0 with the marks zero where
// the store holds no text under the key (document_store.c)
int document_marks(const char *key, DocumentMarks *marks);
// the changes that `changes` writes, `count` of them, with the edits of each, `edits[at]` of them. No two of them
// overlap. Each goes against the text as it was before any. The call writes them from the last to the first, as a view
// writes them. The return is 1 with the shape. It is 0 with the reason written where the store holds no text or an edit
// does not fit it, and then the text goes.
//
// A store with no room for the edit gives 0 and the reason too. The text then stays as it was
int document_edit(const DocumentErrMsgCfg *args);
// the units of the line `line` of the text read whole under `key`, from its unit `from` on, copied into `dst`. That is
// `capacity` of them at the max, with the count of the line into `count`. The return is 1, or 0 with `count` 0 where
// the store holds no such text or line
unsigned long long document_line_units(const DocumentLineUnitsCfg *args);
// whether the text knows the file of the last commit, stored beside it, or that there is none
int document_has_head(const DocumentCfg *args);
// the changes of the text read whole under `key` against its file as the last commit has it (document_store.c, diff.c).
// The call passes each to `each` with `context`, in order. Where `head_given`, the call first stores `head`,
// `head_size` bytes, beside the text as that file, EMBED_NULL for a file that the last commit does not hold. The return
// is 1, or 0 where the store holds no such text or does not know the file of the last commit. The same is true where
// that file is none, or the texts are too far apart
int editor_document_changes(const DocumentOutKeyHeadInputCfg *args);
// the units of the line `line` of that file, copied into `dst`, `capacity` at max, with the count of the line into
// `count`. The return is 1, or 0 with `count` 0 where the store holds no such text, file or line
unsigned long long document_head_line_units(const DocumentLineUnitsCfg *args);
// the matches that find gives for the text under `key` (document_store.c)
int document_find(const DocumentOutNeedleCfg *args);

// how many names the tokens of the text take. The call writes the serial of the table into `serial` where that is not
// EMBED_NULL. The return is 0 where the store holds no text under `key` (document_branch.c)
unsigned int document_names_count(const DocumentNamesCfg *args);
// the name at `name`, put after `out`: 1, or 0 where the store holds no text under `key` or no name is at `name`
// (document_branch.c)
int document_name_read(const DocumentNamesCfg *args);
// the place of the name `text`: the count of names where no name is `text`, and 0 where the store holds no text under
// `key` (document_branch.c)
unsigned int document_name_place(const DocumentNamesCfg *args);
// the colors that the walk works out from now on, passed to `colored`, or to nowhere where it is EMBED_NULL. Where
// `threaded` is 1, walkers on threads of their own walk them out (document_branch.c)
void document_colors_to(const DocumentColoredCfg *args);
// the grammar under `grammar` set to color the text under `key`, or no grammar where `grammar` is empty. The call takes
// the colors off every line of the text and wakes the walk. The return is 1, or 0 where the store holds no text under
// `key` (document_branch.c)
int document_colored_by(const DocumentKeyGrammarCfg *args);
// the walk of every text, taken to its end on the thread of the caller (document_branch.c)
void document_walk(void);
// the telemetry of the walk turned on. Each step writes to the error stream a line with the key of the text, the lines
// that it colored and the origin (document_branch.c)
void document_telemetry_on(void);
// the telemetry of the walk turned off (document_branch.c)
void document_telemetry_off(void);
// how many walkers walk the texts' colors out on threads of their own now (document_branch.c)
unsigned int document_walkers(void);
// The lines from `first` to `last` of the text under `key` go after `out`, the caller's line, as UTF-8. A "\n"
// follows each line but the last. The state of the first line goes into `state`, `capacity` bytes. The state is root
// where the walk has not colored the line, and empty where it does not fit. Returns 1, or 0 where `key` holds no text
// or `out` cannot hold the lines (document_branch.c)
int document_lines_read(const DocumentKeyCfg *args);
// the same lines, read into a cell of the document module for this call alone and given to `each` with `context`. The
// call writes the state as above. The cell goes back before the call returns. The return is 1, or 0 where the store
// holds no text under `key` or the cells cannot meet the lines (document_branch.c)
int document_lines_each(const DocumentKeyCfg *args);
// the lines of the text under `key` that the walk colors, from `*low` to before `*high`. For a paged text, those are
// the lines that the view mirrors, and for any other text every line. The return is 1, or 0 where the store holds no
// text under `key` (document_branch.c)
int document_bounds(const DocumentKeyLowCfg *args);
// The text read whole under `key` goes to `each` with `context` as UTF-8, its lines joined by "\n" and a NUL after the
// last. The text sits in a cell of the document module for this call alone, and the cell goes back before the call
// returns. Returns 1, or 0 where `key` holds no text read whole or the cells cannot meet it (document_branch.c)
int document_text_each(const DocumentKeyCfg *args);
// the text read whole under `key`, put into `out` a line at a time, with its characters as the file had them. Each line
// but the last ends as in the file: with a newline, or with a carriage return and a newline. `out` passes its bytes on
// as it fills, as the line of the file writer does. The return is 1. It is 0 with the reason in `err_msg` where the
// store holds no text read whole under `key`, or where `out` refuses its bytes (document_branch.c)
int document_file_put(const DocumentOutCfg *args);
// the lines from `from` to before `to` of the branch under `key`, now the lines that the view mirrors: those about the
// view. The call passes on a line that the view did not mirror before with the runs that the walk saved for it. The
// walk colors it again where it saves none. The walk colors the lines outside them and passes on no runs for them. The
// return is 1, or 0 where the store holds no text under `key`. A text passes on the runs of every line until the view
// names the lines that it mirrors (document_branch.c)
int document_cache(const DocumentKeyFromCfg *args);
// the `count` lines at `number`, in order, of the text under `key`, walked where they save no runs yet. Where
// `mirrored` is 1, the call records the lines that a mirrored view shows. The return is 1, or 0 where the store holds
// no text under the key (document_branch.c)
int document_runs_walk(const DocumentRunsCfg *args);
// how many runs the line saves: 0 where it saves none or the store holds no text under `key` (document_branch.c)
unsigned int document_line_runs(const DocumentLineRunCfg *args);
// the run `run`'s column and name written where each is not EMBED_NULL: 1, or 0 where the line saves no run `run`
// (document_branch.c)
int document_line_run(const DocumentLineRunCfg *args);
// The walk colors the lines from `first` to `last` of the text under `key` where they save no runs. The lines then go
// as bars into the movable cell `map` of `owner`. Each run with a name is a bar and the empty name a gap. A gap that
// opens a line is `tab` cells a unit, and every other run one cell a unit. A line with no runs is one bar of the empty
// name, its units wide, where the text holds its units. Returns the cell, or EMBED_NULL where the key holds no text or
// the cells cannot meet it.
//
// `capacity` holds the bytes of `map`, and `map` is EMBED_NULL for no cell. The bars go into `map` where it holds them.
// Else `map` goes back, and a new cell takes its place with half its bytes again as room. The new bytes go into
// `capacity`. Thus a map built again for each frame takes no cell while the lines fit
const CarcerMovableEntry *document_map_alloc(const DocumentMapCfg *args);
// The cell a map of `bytes` goes into, as document_map_alloc gives it. That is `map` where it holds them. Else
// `map` goes back, and a new cell of `owner` takes its place with half the bytes again as room. The new bytes go into
// `capacity`. Returns the cell, or EMBED_NULL where the cells cannot meet it
const CarcerMovableEntry *document_map_cell(const DocumentMapCfg *args);
// the runs that the walk saved on the lines from `first` to `last` of the text under `key`, read for the names among
// them. The call takes each name of two units or more once, and leaves out the name that `cursor` is in or at the end
// of. Each name goes to `each` with `context` as UTF-8 before the call returns. The list lives in the document module
// for this call alone. A paged text holds no units here and gives none
void document_words_each(const DocumentWordsCfg *args);
// the lines that open the regions that the line `line` of the text under `key` is in. The call reads them off the
// regions of its lines as the walk colored them. They go into `opener`, outermost first, `max` at max, and the call
// keeps the innermost where more are open. The return is how many, or 0 where the store holds no text under `key`
// (document_branch.c)
unsigned int document_openers(const DocumentKeyLineCfg *args);
// the roles of the run that holds the unit `col` of the line `line` of the text under `key`. The name of the run in the
// grammar gives them (symbols.h). The return is 0 where the store holds no text under the key, or the line saves no
// runs, or `col` is before its first run. Roles of the names that wait for a read give the same return
// (document_branch.c)
unsigned int document_run_roles(const DocumentKeyLineCfg *args);
// the folds of the text under `key`, as the walk passes them on. Each goes to `each` with its first line and the last
// line it hides. It also tells whether the fold shows the line it closes on after what it hides. They go in the order
// of their first lines, and for a paged text they are those of the lines that the view mirrors alone. There are none
// where the cells cannot meet the capacity that the call finds them in. The return is 1, or 0 where the store holds no
// text under `key` (document_branch.c)
int document_folds_each(const DocumentContextCfg *args);

// a branch here under `key` to color the paged text that the pages hold under the same key. The branch reads its lines
// through the pages, and none of them has colors yet. The lines from `from` to before `to` are the lines that the view
// mirrors. The return is 1, or 0 where the pages hold no paged text under `key` or the cells cannot meet the states of
// its lines (document_store.c)
int document_page(const DocumentKeyFromCfg *args);
// the changes of the view, written to the paged text under `key`, and its shape written.
// The edits carry the states of the lines they leave, and the lines they write have no colors. The call wakes the walk.
// The return is 1, or 0 with the reason in `err_msg` (document_store.c)
int document_paged_edit(const DocumentOutCfg *args);

typedef struct
{
    int (*store)(const DocumentTextCfg *args);
    int (*shape)(const DocumentTextCfg *args);
} DocumentTextNs;
EMBED_TABLE_LAYOUT(DocumentTextNs, store, shape);
EMBED_TABLE_STORAGE DocumentTextNs document_text EMBED_UNUSED = {
    .store = document_store,
    .shape = document_shape,
};

typedef struct
{
    unsigned long long (*line_units)(const DocumentLineUnitsCfg *args);
    unsigned long long (*head_line_units)(const DocumentLineUnitsCfg *args);
} DocumentLineUnitsNs;
EMBED_TABLE_LAYOUT(DocumentLineUnitsNs, line_units, head_line_units);
EMBED_TABLE_STORAGE DocumentLineUnitsNs document_line EMBED_UNUSED = {
    .line_units = document_line_units,
    .head_line_units = document_head_line_units,
};

typedef struct
{
    int (*changes)(const DocumentOutKeyHeadInputCfg *args);
} DocumentOutKeyHeadInputNs;
EMBED_TABLE_LAYOUT(DocumentOutKeyHeadInputNs, changes);
EMBED_TABLE_STORAGE DocumentOutKeyHeadInputNs document_out_key_head_input EMBED_UNUSED = {
    .changes = editor_document_changes,
};

typedef struct
{
    void (*release)(const DocumentCfg *args);
    int (*crlf)(const DocumentCfg *args);
    int (*has_head)(const DocumentCfg *args);
} DocumentNs;
EMBED_TABLE_LAYOUT(DocumentNs, release, crlf, has_head);
EMBED_TABLE_STORAGE DocumentNs editor_document EMBED_UNUSED = {
    .release = document_release,
    .crlf = document_crlf,
    .has_head = document_has_head,
};

typedef struct
{
    int (*edit)(const DocumentErrMsgCfg *args);
} DocumentErrMsgNs;
EMBED_TABLE_LAYOUT(DocumentErrMsgNs, edit);
EMBED_TABLE_STORAGE DocumentErrMsgNs document_err_msg EMBED_UNUSED = {
    .edit = document_edit,
};

typedef struct
{
    int (*find)(const DocumentOutNeedleCfg *args);
} DocumentOutNeedleNs;
EMBED_TABLE_LAYOUT(DocumentOutNeedleNs, find);
EMBED_TABLE_STORAGE DocumentOutNeedleNs document_out_needle EMBED_UNUSED = {
    .find = document_find,
};

typedef struct
{
    void (*colors_to)(const DocumentColoredCfg *args);
} DocumentColoredNs;
EMBED_TABLE_LAYOUT(DocumentColoredNs, colors_to);
EMBED_TABLE_STORAGE DocumentColoredNs document_colored EMBED_UNUSED = {
    .colors_to = document_colors_to,
};

typedef struct
{
    int (*colored_by)(const DocumentKeyGrammarCfg *args);
} DocumentKeyGrammarNs;
EMBED_TABLE_LAYOUT(DocumentKeyGrammarNs, colored_by);
EMBED_TABLE_STORAGE DocumentKeyGrammarNs document_key_grammar EMBED_UNUSED = {
    .colored_by = document_colored_by,
};

typedef struct
{
    int (*lines_read)(const DocumentKeyCfg *args);
    int (*lines_each)(const DocumentKeyCfg *args);
    int (*text_each)(const DocumentKeyCfg *args);
} DocumentKeyNs;
EMBED_TABLE_LAYOUT(DocumentKeyNs, lines_read, lines_each, text_each);
EMBED_TABLE_STORAGE DocumentKeyNs document_key EMBED_UNUSED = {
    .lines_read = document_lines_read,
    .lines_each = document_lines_each,
    .text_each = document_text_each,
};

typedef struct
{
    int (*bounds)(const DocumentKeyLowCfg *args);
} DocumentKeyLowNs;
EMBED_TABLE_LAYOUT(DocumentKeyLowNs, bounds);
EMBED_TABLE_STORAGE DocumentKeyLowNs document_key_low EMBED_UNUSED = {
    .bounds = document_bounds,
};

typedef struct
{
    int (*cache)(const DocumentKeyFromCfg *args);
    int (*page)(const DocumentKeyFromCfg *args);
} DocumentKeyFromNs;
EMBED_TABLE_LAYOUT(DocumentKeyFromNs, cache, page);
EMBED_TABLE_STORAGE DocumentKeyFromNs document_key_from EMBED_UNUSED = {
    .cache = document_cache,
    .page = document_page,
};

typedef struct
{
    unsigned int (*openers)(const DocumentKeyLineCfg *args);
    unsigned int (*run_roles)(const DocumentKeyLineCfg *args);
} DocumentKeyLineNs;
EMBED_TABLE_LAYOUT(DocumentKeyLineNs, openers, run_roles);
EMBED_TABLE_STORAGE DocumentKeyLineNs document_key_line EMBED_UNUSED = {
    .openers = document_openers,
    .run_roles = document_run_roles,
};

typedef struct
{
    int (*folds_each)(const DocumentContextCfg *args);
} DocumentContextNs;
EMBED_TABLE_LAYOUT(DocumentContextNs, folds_each);
EMBED_TABLE_STORAGE DocumentContextNs document_context EMBED_UNUSED = {
    .folds_each = document_folds_each,
};

typedef struct
{
    int (*paged_edit)(const DocumentOutCfg *args);
    int (*file_put)(const DocumentOutCfg *args);
} DocumentOutNs;
EMBED_TABLE_LAYOUT(DocumentOutNs, paged_edit, file_put);
EMBED_TABLE_STORAGE DocumentOutNs document_out EMBED_UNUSED = {
    .paged_edit = document_paged_edit,
    .file_put = document_file_put,
};

typedef struct
{
    unsigned int (*count)(const DocumentNamesCfg *args);
    int (*read)(const DocumentNamesCfg *args);
    unsigned int (*place)(const DocumentNamesCfg *args);
} DocumentNamesNs;
EMBED_TABLE_LAYOUT(DocumentNamesNs, count, read, place);
EMBED_TABLE_STORAGE DocumentNamesNs document_names EMBED_UNUSED = {
    .count = document_names_count,
    .read = document_name_read,
    .place = document_name_place,
};

typedef struct
{
    int (*runs_walk)(const DocumentRunsCfg *args);
} DocumentRunsNs;
EMBED_TABLE_LAYOUT(DocumentRunsNs, runs_walk);
EMBED_TABLE_STORAGE DocumentRunsNs document_runs EMBED_UNUSED = {
    .runs_walk = document_runs_walk,
};

typedef struct
{
    unsigned int (*count)(const DocumentLineRunCfg *args);
    int (*read)(const DocumentLineRunCfg *args);
} DocumentLineRunNs;
EMBED_TABLE_LAYOUT(DocumentLineRunNs, count, read);
EMBED_TABLE_STORAGE DocumentLineRunNs document_line_run_table EMBED_UNUSED = {
    .count = document_line_runs,
    .read = document_line_run,
};

typedef struct
{
    const CarcerMovableEntry *(*map_alloc)(const DocumentMapCfg *args);
    const CarcerMovableEntry *(*map_cell)(const DocumentMapCfg *args);
} DocumentMapNs;
EMBED_TABLE_LAYOUT(DocumentMapNs, map_alloc, map_cell);
EMBED_TABLE_STORAGE DocumentMapNs document_map EMBED_UNUSED = {
    .map_alloc = document_map_alloc,
    .map_cell = document_map_cell,
};

typedef struct
{
    void (*words_each)(const DocumentWordsCfg *args);
} DocumentWordsNs;
EMBED_TABLE_LAYOUT(DocumentWordsNs, words_each);
EMBED_TABLE_STORAGE DocumentWordsNs document_words EMBED_UNUSED = {
    .words_each = document_words_each,
};

#endif

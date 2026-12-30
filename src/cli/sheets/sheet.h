// tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
// SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
// sheet.h: the sheets that open over the editor. They are Clone Repository, Plugins, Toolchains and New Language
// Plugin, and the two forms that add a toolchain and a group. A sheet is a title, the buttons under it, its fields and
// its rows. The window draws them from here, and gives back each press and each key (sheet.c). The file sheet_rows.c
// makes the rows of the plugins and the toolchains
#ifndef CLI_SHEET_H
#define CLI_SHEET_H
#include "../command_line/view_commands.h"
#include "base/system_calls/system_calls.h"

typedef struct CliSheetCfg CliSheetCfg;

// the sheets, with none open first
#define CLI_SHEET_NONE 0u
#define CLI_SHEET_CLONE 1u
#define CLI_SHEET_PLUGINS 2u
#define CLI_SHEET_TOOLCHAINS 3u
#define CLI_SHEET_TOOLCHAIN_ADD 4u
#define CLI_SHEET_GROUP_ADD 5u
#define CLI_SHEET_PLUGIN_NEW 6u

// The acts of the buttons, the switches and the choices, with none first. The label of each is in cli_sheet_label
#define CLI_SHEET_ACT_NONE 0u
#define CLI_SHEET_ACT_CHECK 1u
#define CLI_SHEET_ACT_TOOLCHAIN_ADD 2u
#define CLI_SHEET_ACT_GROUP_ADD 3u
#define CLI_SHEET_ACT_IMP_PATH 4u
#define CLI_SHEET_ACT_CHOOSE 5u
#define CLI_SHEET_ACT_FORGET 6u
#define CLI_SHEET_ACT_PAGE 7u
#define CLI_SHEET_ACT_INSTALL 8u
#define CLI_SHEET_ACT_PATH 9u
#define CLI_SHEET_ACT_USE 10u
#define CLI_SHEET_ACT_REMOVE 11u
#define CLI_SHEET_ACT_GROUP_REMOVE 12u
#define CLI_SHEET_ACT_PLUGINS_FOLDER 13u
#define CLI_SHEET_ACT_RELOAD 14u
#define CLI_SHEET_ACT_SWITCH 15u
#define CLI_SHEET_ACT_BESIDE 16u
#define CLI_SHEET_ACT_ELSEWHERE 17u
#define CLI_SHEET_ACT_CLONE 18u
#define CLI_SHEET_ACT_ADD 19u
#define CLI_SHEET_ACT_CANCEL 20u
#define CLI_SHEET_ACT_CREATE 21u
#define CLI_SHEET_ACT_REPLACE 22u
#define CLI_SHEET_ACT_OPEN_FOLDER 23u
#define CLI_SHEET_ACTS 24u

// the texts of the document store that the preview of a new plugin shows: the sample, and the plugin.json
#define CLI_SHEET_SAMPLE_KEY "sheet:sample"
#define CLI_SHEET_PLUGIN_KEY "sheet:plugin.json"

// what the window does after an act or a key: nothing, the sheet closed, or the command of cli_sheet_words run
#define CLI_SHEET_STAYS 0u
#define CLI_SHEET_CLOSES 1u
#define CLI_SHEET_COMMAND 2u

// the most rows of a sheet, the acts of a row, the buttons under a title, and the fields. Then the bytes of an id, a
// title, a note and a detail
#define CLI_SHEET_ROWS 192u
#define CLI_SHEET_ROW_ACTS 3u
#define CLI_SHEET_HEAD_ACTS 4u
#define CLI_SHEET_FIELDS 11u
#define CLI_SHEET_ID 64u
#define CLI_SHEET_TITLE 128u
#define CLI_SHEET_NOTE 256u
#define CLI_SHEET_DETAIL 384u

// the two kinds of a row, and the marks at its left: none, found, found with something left to do, and not found. Then
// a switch that is on, and one that is off
#define CLI_SHEET_ROW_GROUP 0u
#define CLI_SHEET_ROW_ITEM 1u
#define CLI_SHEET_MARK_NONE 0u
#define CLI_SHEET_MARK_GOOD 1u
#define CLI_SHEET_MARK_PART 2u
#define CLI_SHEET_MARK_MISSING 3u
#define CLI_SHEET_MARK_ON 4u
#define CLI_SHEET_MARK_OFF 5u

// A row. A group has its title alone, and an act where it is empty. An item has its id and its title, and a note under
// the title. At its right it has its state, with a detail under it. `struck` is the text of the state's line that a
// line goes through, as the extensions that another plugin opens
typedef struct
{
    unsigned int kind;
    unsigned int mark;
    char id[CLI_SHEET_ID];
    char title[CLI_SHEET_TITLE];
    char note[CLI_SHEET_NOTE];
    char state[CLI_SHEET_NOTE];
    char struck[CLI_SHEET_TITLE];
    char detail[CLI_SHEET_DETAIL];
    unsigned int act[CLI_SHEET_ROW_ACTS];
} CliSheetRow;

typedef struct
{
    unsigned int count;
    CliSheetRow row[CLI_SHEET_ROWS];
} CliSheetRows;

// a field: the ID of its label, that of what it shows while it is empty, and its text
typedef struct
{
    const char *label;
    const char *hint;
    char text[PATH_MAX_LEN];
    unsigned long long length;
} CliSheetField;

// The sheet that is open. `serial` is new for each sheet, and the window starts each at its top. `line` is a sentence
// under the title. `shown` holds the places of the rows that the search lets through. `elsewhere` is the choice of the
// clone's folder. While a clone runs, `cloning` is 1, `stage` has the ID of what git does, and `percent` is how far.
//
// The form of a new plugin has the lines of its two texts, and `ready` is 1 where Create can write them. `replace` is
// the choice to write over a plugin of the same id. `drafts` counts the previews made, and the window reads their
// colors again as it changes
typedef struct
{
    unsigned int kind;
    unsigned int serial;
    const char *title;
    char line[CLI_SHEET_DETAIL * 2u];
    unsigned int head[CLI_SHEET_HEAD_ACTS];
    CliSheetField field[CLI_SHEET_FIELDS];
    unsigned int fields;
    unsigned int focused;
    unsigned int shown[CLI_SHEET_ROWS];
    unsigned int count;
    int elsewhere;
    int working;
    int cloning;
    const char *stage;
    unsigned int percent;
    unsigned long long sample_lines;
    unsigned long long text_lines;
    int ready;
    int replace;
    unsigned int drafts;
} CliSheet;

// The command of `args` run where it opens a sheet: clone, plugins, toolchains or new-plugin with no words. 1, or 0
// where the command is none of them
int cli_sheet_command(const CliViewCommandsCfg *args);
const CliSheet *cli_sheet(void);
// the row at the place `at` of those that show, EMBED_NULL past them
const CliSheetRow *cli_sheet_row(unsigned int at);
// the ID of the label of the act `act`
const char *cli_sheet_label(unsigned int act);
// the act `act` of the row at the place `row` of those that show, or of the sheet: one of CLI_SHEET_STAYS and the two
// after it
unsigned int cli_sheet_act(const CliSheetCfg *args);
// the words of the command that an act asked the window to run, its name first, `count_out` of them
const char *const *cli_sheet_words(unsigned int *count_out);
// The field `at` takes the keys. `length` bytes of `text` typed in the field with the keys. Then the key `name`, which
// moves between the fields, erases, or does the act of the sheet
void cli_sheet_focus(const CliSheetCfg *args);
void cli_sheet_typed(const CliSheetCfg *args);
unsigned int cli_sheet_key(const CliSheetCfg *args);
// the sheet closed by the window
void cli_sheet_closed(void);
// The function that wakes the thread of the view, for work that ends on another thread. Then each work that ended
// taken in, 1 where the sheet changed. Last, whether work goes on
void cli_sheet_begin(void (*woken)(void));
int cli_sheet_step(void);
int cli_sheet_waits(void);

struct CliSheetCfg
{
    unsigned int act;
    unsigned int row;
    unsigned int at;
    const char *text;
    unsigned long long length;
    const char *name;
};

typedef struct
{
    unsigned int (*act)(const CliSheetCfg *args);
    void (*focus)(const CliSheetCfg *args);
    void (*typed)(const CliSheetCfg *args);
    unsigned int (*key)(const CliSheetCfg *args);
} CliSheetNs;
EMBED_TABLE_LAYOUT(CliSheetNs, act, focus, typed, key);
EMBED_TABLE_STORAGE CliSheetNs cli_sheet_table EMBED_UNUSED = {
    .act = cli_sheet_act,
    .focus = cli_sheet_focus,
    .typed = cli_sheet_typed,
    .key = cli_sheet_key,
};

#endif

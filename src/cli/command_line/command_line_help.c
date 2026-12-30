// tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
// SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
// command_line_help.c: the help, made from the menus. With no words it is a row for each menu. With a menu it is a row
// for each of its commands, and with a command it is that command alone. The whole list has every command of every
// menu.
//
// A usage goes in a left column, and what it does wraps beside it. A mark is on each command that acts in the window.
// The message `command-help.<menu>.<chain>` has what a command does past its label.
//
// The file also has the keys of every command that has some, by menu. It has the words that can follow a menu, which
// are its commands and its jobs or their subjects. Last is the completion script for bash, zsh, fish or PowerShell. The
// script queries impero itself for the words after the first
#include "base/callback_cfg/callback_cfg.h"
#include "command_line_entry.h"
#include "command_help.h"
#include "program/command_line/command_line_internal.h"
#include "program/command_line/commands.h"
#include "text/messages/messages.h"
#include "text/text.h"

// What the call makes the help into: the widest usage that the left column takes, and where the call writes the help.
// Also whether a row has the mark
typedef struct
{
    unsigned long long pad;
    VerbaLinea *out;
    int marked;
} CliHelpCreated;
// the widest that a usage in the help's left column is. A wider one goes on lines of its own, with its label under it
// in the column
#define CLI_HELP_COLUMN 44ULL

// the max groups one menu of jobs names
#define CLI_HELP_GROUPS 64u

// the longest row of the help, its usage or what it describes
#define CLI_HELP_ROW 4096u

// the longest chain of commands that a page of the help is for, and the longest ID of its message
#define CLI_HELP_CHAIN (LABEL_MAX_LEN * 4u)

// A row's lines as the wrap makes them. The usage of the row goes to the left of the first line, where the usage is not
// alone. Also the help made
typedef struct
{
    const char *left;
    unsigned long long pad;
    VerbaLinea *out;
    unsigned int count;
} CliHelpLines;

void command_line_help_wrap(const CommandLineTextEachCtx *args)
{
    const char *text = args->text;
    char line_text[CLI_HELP_ROW * 2u];
    VerbaLinea line = {line_text, EMBED_SIZEOF(line_text), 0ULL};
    unsigned long long characters = 0ULL;
    int any = 0;
    const char *word_text = text;
    for (;;)
    {
        const char *const space = cellul.chr(&(CatenaFinitaCfg){.src = word_text, .cap = POOL_BYTES, .byte = ' '});
        const unsigned long long size = (space != EMBED_NULL)
                                            ? (unsigned long long)(space - word_text)
                                            : cellul.len(&(CatenaFinitaCfg){.src = word_text, .cap = POOL_BYTES});
        const unsigned long long length =
            EMBED_CALL(text_size_byte.characters, TextSizeByteCfg, .text = word_text, .size = size);
        const unsigned long long lead = any ? args->indent : 0ULL;
        if ((line.at > 0ULL) && (lead + characters + 1ULL + length > args->width))
        {
            char out[CLI_HELP_ROW * 2u + 128u];
            VerbaLinea led = {out, EMBED_SIZEOF(out), 0ULL};
            for (unsigned long long at = 0ULL; at < lead; at += 1ULL)
            {
                mmgr_line_ch(&led, ' ');
            }
            mmgr_line_put_n(&led, line_text, line.at);
            EMBED_CALL(args->each, EachLineSizeCfg, .context = args->context, .line = out,
                       .size = mmgr_line_ok(&led) ? led.at : 0ULL);
            any = 1;
            line.at = 0ULL;
            characters = 0ULL;
        }
        if (line.at > 0ULL)
        {
            mmgr_line_ch(&line, ' ');
            characters += 1ULL;
        }
        mmgr_line_put_n(&line, word_text, size);
        characters += length;
        if (space == EMBED_NULL)
        {
            break;
        }
        word_text = space + 1;
    }
    char out[CLI_HELP_ROW * 2u + 128u];
    VerbaLinea led = {out, EMBED_SIZEOF(out), 0ULL};
    for (unsigned long long at = 0ULL, lead = any ? args->indent : 0ULL; at < lead; at += 1ULL)
    {
        mmgr_line_ch(&led, ' ');
    }
    mmgr_line_put_n(&led, line_text, mmgr_line_ok(&line) ? line.at : 0ULL);
    EMBED_CALL(args->each, EachLineSizeCfg, .context = args->context, .line = out,
               .size = mmgr_line_ok(&led) ? led.at : 0ULL);
}

// a line of a usage that is alone, written led by two spaces
static void help_alone(const EachLineSizeCfg *args)
{
    VerbaLinea *const out = args->context;
    mmgr_line_put(out, "  ");
    mmgr_line_put_n(out, args->line, args->size);
    mmgr_line_ch(out, '\n');
}

// A line of what a row describes. The usage of the row is to the left of the first line, where the usage is not alone
static void help_adjacent(const EachLineSizeCfg *args)
{
    unsigned long long size = args->size;
    CliHelpLines *const lines = args->context;
    const char *const left = ((lines->count == 0u) && (lines->left != EMBED_NULL)) ? lines->left : "";
    mmgr_line_put(lines->out, "  ");
    mmgr_line_put(lines->out, left);
    for (unsigned long long at = EMBED_CALL(text_size_byte.characters, TextSizeByteCfg, .text = left,
                                            .size = cellul.len(&(CatenaFinitaCfg){.src = left, .cap = POOL_BYTES}));
         at < lines->pad; at += 1ULL)
    {
        mmgr_line_ch(lines->out, ' ');
    }
    mmgr_line_put(lines->out, "  ");
    mmgr_line_put_n(lines->out, args->line, size);
    mmgr_line_ch(lines->out, '\n');
    lines->count += 1u;
}

// What one call of the help works in, a cell of the temporary tier that the call takes and gives back. It has the
// groups of a menu of jobs, and the command that a page is for. Then come the usage of that command and the ID of its
// message
typedef struct
{
    char groups[CLI_HELP_GROUPS][LABEL_MAX_LEN];
    CommandLineItem item;
    char usage[CLI_HELP_ROW];
    char id[CLI_HELP_CHAIN];
} CliHelpCell;

typedef struct CommandLineHelpCtx CommandLineHelpCtx;
struct CommandLineHelpCtx
{
    CliHelpCreated *made;
    const char *usage;
    const char *desc;
    VerbaLinea *out;
    int quoted;
    CliHelpCell *cell;
    unsigned int menu;
    unsigned int list;
    const char *words;
    const CommandLineItem *items;
    unsigned int count;
    void (*rows)(const CommandLineHelpCtx *args);
};
// a row of the help: where `made->out` is EMBED_NULL its usage counted toward the left column's width, else written
EMBED_INLINE void help_row(const CommandLineHelpCtx *args)
{
    const unsigned long long characters =
        EMBED_CALL(text_size_byte.characters, TextSizeByteCfg, .text = args->usage,
                   .size = cellul.len(&(CatenaFinitaCfg){.src = args->usage, .cap = POOL_BYTES}));
    if (args->made->out == EMBED_NULL)
    {
        if ((characters <= CLI_HELP_COLUMN) && (characters > args->made->pad))
        {
            args->made->pad = characters;
        }
        return;
    }
    const int alone = characters > args->made->pad;
    if (alone)
    {
        EMBED_CALL(command_line_text_each_internal.help_wrap, CommandLineTextEachCtx, .text = args->usage,
                   .width = HELP_WIDTH - 2ULL, .indent = 2ULL, .each = help_alone, .context = args->made->out);
    }
    CliHelpLines lines = {alone ? EMBED_NULL : args->usage, args->made->pad, args->made->out, 0u};
    EMBED_CALL(command_line_text_each_internal.help_wrap, CommandLineTextEachCtx, .text = args->desc,
               .width = HELP_WIDTH - args->made->pad - 4ULL, .indent = 0ULL, .each = help_adjacent, .context = &lines);
}

// 1 where the item acts in the window, which the help marks. A setting goes to the settings, and opens no window. An
// item with rows under it is no command
EMBED_INLINE int help_marked(const CommandLineItem *item)
{
    return !item->console && !item->setting && (item->list == 0u);
}

// the rows of `items`, `count` of them, each with the words `words` before its command
static void help_items(const CommandLineHelpCtx *args)
{
    char usage_text[CLI_HELP_ROW];
    char desc_buf[CLI_HELP_ROW];
    for (unsigned int at = 0u; at < args->count; at += 1u)
    {
        const CommandLineItem *const item = &args->items[at];
        VerbaLinea usage = {usage_text, EMBED_SIZEOF(usage_text), 0ULL};
        mmgr_line_put(&usage, args->words);
        mmgr_line_ch(&usage, ' ');
        mmgr_line_put(&usage, item->command);
        mmgr_line_ch(&usage, ' ');
        mmgr_line_put(&usage, item->args);
        usage.at = EMBED_CALL(text_size_byte.trimmed_end, TextSizeByteCfg, .text = usage_text,
                              .size = mmgr_line_ok(&usage) ? usage.at : 0ULL);
        (void)mmgr_line_finish(&usage);
        VerbaLinea desc = {desc_buf, EMBED_SIZEOF(desc_buf), 0ULL};
        mmgr_line_put(&desc, help_marked(item) ? "* " : "");
        args->made->marked = args->made->marked || help_marked(item);
        mmgr_line_put(&desc, item->label);
        (void)mmgr_line_finish(&desc);
        EMBED_CALL(help_row, CommandLineHelpCtx, .made = args->made, .usage = usage_text, .desc = desc_buf);
    }
}

// what the jobs of the menu `menu` do, written to `out`: 1, or 0 where it is no menu of jobs
static int help_jobs_put(const CommandLineHelpCtx *args)
{
    const unsigned int groups = EMBED_CALL(commands_menu_groups.menu_groups, CommandsMenuGroupsCfg, .menu = args->menu,
                                           .groups = args->cell->groups, .capacity = CLI_HELP_GROUPS);
    char named[ERR_MSG_MAX_LEN];
    VerbaLinea named_line = {named, EMBED_SIZEOF(named), 0ULL};
    for (unsigned int group = 0u; group < groups; group += 1u)
    {
        mmgr_line_put(&named_line, (group > 0u) ? command_line_message("list.and") : "");
        mmgr_line_put(&named_line, args->cell->groups[group]);
    }
    (void)mmgr_line_finish(&named_line);
    if (groups > 0u)
    {
        command_line_message_put(&(MessageCfg){.id = "command-line-help.group-jobs",
                                               .out = args->out,
                                               .names = (const char *const[]){"groups"},
                                               .values = (const char *const[]){named},
                                               .count = 1u});
    }
    return groups > 0u;
}

// the rows of the menu `menu`: its commands, then its jobs where it is a menu of jobs
static void help_menu(const CommandLineHelpCtx *args)
{
    char words[LABEL_MAX_LEN + 8u];
    char word_text[LABEL_MAX_LEN];
    EMBED_CALL(commands_menu_word.menu_word, CommandsMenuWordCfg, .menu = args->menu, .word_out = word_text);
    VerbaLinea first = {words, EMBED_SIZEOF(words), 0ULL};
    mmgr_line_put(&first, "imp ");
    mmgr_line_put(&first, word_text);
    (void)mmgr_line_finish(&first);
    const unsigned int count = menu_items_count(&(MenusCfg){.menu = args->menu});
    CommandLineItem *const rows = command_line_items_alloc(&(MenusCfg){.count = count});
    const unsigned int items = (rows != EMBED_NULL)
                                   ? EMBED_CALL(commands_menu_capacity.menu_items, CommandsMenuCapacityCfg,
                                                .menu = args->menu, .items = rows, .capacity = count)
                                   : 0u;
    EMBED_CALL(help_items, CommandLineHelpCtx, .made = args->made, .words = words, .items = rows, .count = items);
    items_release(&(MenusCfg){.items = rows});
    char desc_buf[CLI_HELP_ROW];
    VerbaLinea desc = {desc_buf, EMBED_SIZEOF(desc_buf), 0ULL};
    if (!EMBED_CALL(help_jobs_put, CommandLineHelpCtx, .out = &desc, .cell = args->cell, .menu = args->menu))
    {
        return;
    }
    (void)mmgr_line_finish(&desc);
    char usage_text[CLI_HELP_ROW];
    char split[LABEL_MAX_LEN];
    EMBED_CALL(commands_menu_split.menu_split, CommandsMenuSplitCfg, .menu = args->menu, .split = split);
    VerbaLinea usage = {usage_text, EMBED_SIZEOF(usage_text), 0ULL};
    mmgr_line_put(&usage, words);
    if (split[0] != '\0')
    {
        mmgr_line_put(&usage, " [");
        mmgr_line_put(&usage, split);
        mmgr_line_ch(&usage, ']');
    }
    mmgr_line_put(&usage, " [job]");
    (void)mmgr_line_finish(&usage);
    EMBED_CALL(help_row, CommandLineHelpCtx, .made = args->made, .usage = usage_text, .desc = desc_buf);
}

// the rows of the words that no menu has
static void help_general(const CommandLineHelpCtx *args)
{
    static const char *const s_general[][2] = {
        {"imp help <menu> [command]", "command-line-help.one-command"},
        {"imp help --all", "command-line-help.all"},
        {"imp run <job> [key=value] [-- words]", "command-line-help.run-job"},
        {"imp list | show <job> | bridge [key]", "command-line-help.list-show-bridge"},
        {"imp <file>[:line[:column]]", "command-line-help.open-file"},
        {"imp --completions <shell>", "command-line-help.completions"},
        {"imp help", "command-line-help.help"},
        {"tab", "command-line-help.open-window"},
    };
    for (unsigned int at = 0u; at < EMBED_SIZEOF(s_general) / EMBED_SIZEOF(s_general[0]); at += 1u)
    {
        EMBED_CALL(help_row, CommandLineHelpCtx, .made = args->made, .usage = s_general[at][0],
                   .desc = command_line_message(s_general[at][1]));
    }
}

// A row for each menu, with its title and the count of its commands. A menu that has jobs alone names its jobs
static void help_index(const CommandLineHelpCtx *args)
{
    for (unsigned int menu = 0u; menu < command_line_menus(); menu += 1u)
    {
        char word_text[LABEL_MAX_LEN];
        char title[LABEL_MAX_LEN];
        char usage_text[LABEL_MAX_LEN + 16u];
        char desc_buf[CLI_HELP_ROW];
        EMBED_CALL(commands_menu_word.menu_word, CommandsMenuWordCfg, .menu = menu, .word_out = word_text);
        EMBED_CALL(commands_menu_title.menu_title, CommandsMenuTitleCfg, .menu = menu, .title = title);
        VerbaLinea usage = {usage_text, EMBED_SIZEOF(usage_text), 0ULL};
        mmgr_line_put(&usage, "imp help ");
        mmgr_line_put(&usage, word_text);
        (void)mmgr_line_finish(&usage);
        VerbaLinea desc = {desc_buf, EMBED_SIZEOF(desc_buf), 0ULL};
        const unsigned long long commands = menu_items_count(&(MenusCfg){.menu = menu});
        if (commands > 0ULL)
        {
            command_line_message_put(&(MessageCfg){.id = "command-line-help.menu-commands",
                                                   .out = &desc,
                                                   .names = (const char *const[]){"title"},
                                                   .values = (const char *const[]){title},
                                                   .count = 1u,
                                                   .number_names = (const char *const[]){"count"},
                                                   .numbers = &commands,
                                                   .number_count = 1u});
        }
        else
        {
            (void)EMBED_CALL(help_jobs_put, CommandLineHelpCtx, .out = &desc, .cell = args->cell, .menu = menu);
        }
        (void)mmgr_line_finish(&desc);
        EMBED_CALL(help_row, CommandLineHelpCtx, .made = args->made, .usage = usage_text, .desc = desc_buf);
    }
    help_general(args);
}

// the rows of every menu, then those of the words that no menu has
static void help_every(const CommandLineHelpCtx *args)
{
    for (unsigned int menu = 0u; menu < command_line_menus(); menu += 1u)
    {
        EMBED_CALL(help_menu, CommandLineHelpCtx, .made = args->made, .cell = args->cell, .menu = menu);
    }
    help_general(args);
}

// the rows under the list `list`, each with the words `words` before it
static void help_under(const CommandLineHelpCtx *args)
{
    const unsigned int count = command_line_rows_count(&(MenusCfg){.list = args->list});
    CommandLineItem *const under = command_line_items_alloc(&(MenusCfg){.count = count});
    const unsigned int rows =
        (under != EMBED_NULL)
            ? command_line_menu_rows(&(MenusCfg){.list = args->list, .items = under, .capacity = count})
            : 0u;
    EMBED_CALL(help_items, CommandLineHelpCtx, .made = args->made, .words = args->words, .items = under, .count = rows);
    items_release(&(MenusCfg){.items = under});
}

// The rows that `rows` makes, written to `out`. The first pass counts the width of the left column, and the second
// writes. Returns 1 where a row has the mark, else 0
static int help_table(const CommandLineHelpCtx *args)
{
    CliHelpCreated made = {0ULL, EMBED_NULL, 0};
    CommandLineHelpCtx pass = *args;
    pass.made = &made;
    args->rows(&pass);
    made.pad = (made.pad > 0ULL) ? made.pad : CLI_HELP_COLUMN;
    made.out = args->out;
    args->rows(&pass);
    return made.marked;
}

// what the mark means, after an empty line
static void help_mark(VerbaLinea *out)
{
    mmgr_line_ch(out, '\n');
    mmgr_line_put(out, command_line_message("command-line-help.marked"));
    mmgr_line_ch(out, '\n');
}

// a cell for one call of the help, which starts zero, or EMBED_NULL where the tier refuses it
static CliHelpCell *help_cell_alloc(void)
{
    CliHelpCell *const cell = g_platform_guard->temporary_buf_alloc(EMBED_SIZEOF(*cell), g_command_line_owner);
    if (cell != EMBED_NULL)
    {
        memor.set(&(MemoriaCfg){.dst = cell, .val = 0, .bytes = EMBED_SIZEOF(*cell)});
    }
    return cell;
}

// the message `id` on lines of its own after an empty line, where the messages have it
static void help_told(const CommandLineHelpCtx *args)
{
    const char *const told = command_line_message(args->words);
    if (told != args->words)
    {
        mmgr_line_ch(args->out, '\n');
        mmgr_line_put(args->out, told);
        mmgr_line_ch(args->out, '\n');
    }
}

void command_line_help(const CommandLineOutErrMsgShellCtx *args)
{
    VerbaLinea *const out = args->out;
    mmgr_line_put(out, command_line_message("command-line-help.intro"));
    mmgr_line_put(out, command_line_message("command-line-help.marked"));
    mmgr_line_put(out, "\n\n");
    CliHelpCell *const cell = help_cell_alloc();
    if (cell != EMBED_NULL)
    {
        (void)EMBED_CALL(help_table, CommandLineHelpCtx, .out = out, .cell = cell, .rows = help_every);
        g_platform_guard->buf_release(cell, g_command_line_owner);
    }
    mmgr_line_put(out, command_line_message("command-line-help.footer-root"));
    mmgr_line_put(out, command_line_message("command-line-help.footer"));
    mmgr_line_put(out, command_line_message("command-help.help.pointer"));
    mmgr_line_ch(out, '\n');
    mmgr_line_put(out, command_line_message("command-help.edit.macro-record"));
    mmgr_line_ch(out, '\n');
    mmgr_line_put(out, command_line_message("command-help.sessions"));
    mmgr_line_ch(out, '\n');
    EMBED_CALL(help_told, CommandLineHelpCtx, .out = out, .words = "command-help.run");
}

// The page of the command in the cell, with its usage and the ID of its message beside it. It has the words that the
// command takes, its label and its keys. Then come what it asks for, what it does, and the commands under it
static void help_command(const CommandLineHelpCtx *args)
{
    const CommandLineItem *const item = &args->cell->item;
    VerbaLinea *const out = args->out;
    // the words of a page's rows are the usage with no arguments
    char words[CLI_HELP_CHAIN];
    (void)cellul.copy(&(CatenaFinitaCfg){.dst = words, .src = args->cell->usage, .cap = EMBED_SIZEOF(words)});
    char usage_text[CLI_HELP_ROW * 2u];
    VerbaLinea usage = {usage_text, EMBED_SIZEOF(usage_text), 0ULL};
    mmgr_line_put(&usage, words);
    mmgr_line_put(&usage, (item->args[0] != '\0') ? " " : "");
    mmgr_line_put(&usage, item->args);
    (void)mmgr_line_finish(&usage);
    EMBED_CALL(command_line_text_each_internal.help_wrap, CommandLineTextEachCtx, .text = usage_text,
               .width = HELP_WIDTH - 2ULL, .indent = 2ULL, .each = help_alone, .context = out);
    mmgr_line_put(out, help_marked(item) ? "\n  * " : "\n  ");
    mmgr_line_put(out, item->label);
    if (item->keys[0] != '\0')
    {
        mmgr_line_put(out, "  ");
        mmgr_line_put(out, item->keys);
    }
    if ((item->also != EMBED_NULL) && (item->also[0] != '\0'))
    {
        mmgr_line_put(out, "  ");
        mmgr_line_put(out, item->also);
    }
    mmgr_line_ch(out, '\n');
    if ((item->input != EMBED_NULL) && (item->input[0] != '\0'))
    {
        mmgr_line_put(out, "  ");
        mmgr_line_put(out, item->input);
        mmgr_line_put(out, ((item->hint != EMBED_NULL) && (item->hint[0] != '\0')) ? "  " : "");
        mmgr_line_put(out, (item->hint != EMBED_NULL) ? item->hint : "");
        mmgr_line_ch(out, '\n');
    }
    EMBED_CALL(help_told, CommandLineHelpCtx, .out = out, .words = args->cell->id);
    int marked = help_marked(item);
    if (item->list != 0u)
    {
        mmgr_line_ch(out, '\n');
        marked = EMBED_CALL(help_table, CommandLineHelpCtx, .out = out, .list = item->list, .words = words,
                            .rows = help_under);
    }
    if (marked)
    {
        help_mark(out);
    }
}

// the page of the menu `menu`: its title, its commands, and what they do together
static void help_menu_page(const CommandLineHelpCtx *args)
{
    char title[LABEL_MAX_LEN];
    EMBED_CALL(commands_menu_title.menu_title, CommandsMenuTitleCfg, .menu = args->menu, .title = title);
    mmgr_line_put(args->out, title);
    mmgr_line_put(args->out, "\n\n");
    const int marked = EMBED_CALL(help_table, CommandLineHelpCtx, .out = args->out, .cell = args->cell,
                                  .menu = args->menu, .rows = help_menu);
    EMBED_CALL(help_told, CommandLineHelpCtx, .out = args->out, .words = args->cell->id);
    if (marked)
    {
        help_mark(args->out);
    }
}

// a word that names nothing: the message that has why, the text that takes it, and the words that the message takes
typedef struct
{
    VerbaLinea *err_msg;
    const char *id;
    const char *title;
    const char *word;
    const char *first;
    const char *command;
} CommandHelpWhyCtx;

// why the word `word` names nothing, put on `err_msg` as the message `id`: COMMAND_HELP_REFUSED
static int help_refused(const CommandHelpWhyCtx *args)
{
    command_line_message_put(
        &(MessageCfg){.id = args->id,
                      .out = args->err_msg,
                      .names = (const char *const[]){"title", "words", "first", "word", "command"},
                      .values = (const char *const[]){args->title, args->word, args->first, args->word, args->command},
                      .count = 5u});
    return COMMAND_HELP_REFUSED;
}

// command_help of a menu, or of a command and the chain under it, working in `cell`
static int help_words(const CommandHelpCfg *args, CliHelpCell *cell)
{
    const char *const first = args->words[0];
    VerbaLinea usage = {cell->usage, EMBED_SIZEOF(cell->usage), 0ULL};
    VerbaLinea id = {cell->id, EMBED_SIZEOF(cell->id), 0ULL};
    mmgr_line_put(&usage, "imp ");
    mmgr_line_put(&id, "command-help.");
    unsigned int menu = 0u;
    if (!EMBED_CALL(commands_word.menu_by_name, CommandsWordCfg, .word_text = first, .menu_pointer = &menu))
    {
        if (!EMBED_CALL(commands_menu.item_command, CommandsMenuCfg, .list = line_list(), .word_text = first,
                        .item = &cell->item))
        {
            return EMBED_CALL(help_refused, CommandHelpWhyCtx, .err_msg = args->err_msg,
                              .id = "command-line-run.impero-takes-no-imp", .title = "", .word = first, .first = first,
                              .command = "");
        }
        // the row of a word of the command line itself says nothing of where it runs, and all of them run here
        cell->item.console = 1;
        mmgr_line_put(&usage, first);
        mmgr_line_put(&id, first);
        (void)mmgr_line_finish(&usage);
        (void)mmgr_line_finish(&id);
        EMBED_CALL(help_command, CommandLineHelpCtx, .out = args->out, .cell = cell);
        return COMMAND_HELP_WRITTEN;
    }
    char word_text[LABEL_MAX_LEN];
    EMBED_CALL(commands_menu_word.menu_word, CommandsMenuWordCfg, .menu = menu, .word_out = word_text);
    mmgr_line_put(&usage, word_text);
    mmgr_line_put(&id, word_text);
    if (args->count == 1u)
    {
        (void)mmgr_line_finish(&id);
        EMBED_CALL(help_menu_page, CommandLineHelpCtx, .out = args->out, .cell = cell, .menu = menu);
        return COMMAND_HELP_WRITTEN;
    }
    if (!EMBED_CALL(commands_menu.menu_command, CommandsMenuCfg, .menu = menu, .word_text = args->words[1],
                    .item = &cell->item))
    {
        if (EMBED_CALL(commands_menu_groups.menu_groups, CommandsMenuGroupsCfg, .menu = menu, .groups = cell->groups,
                       .capacity = CLI_HELP_GROUPS) > 0u)
        {
            return COMMAND_HELP_JOB;
        }
        char title[LABEL_MAX_LEN];
        EMBED_CALL(commands_menu_title.menu_title, CommandsMenuTitleCfg, .menu = menu, .title = title);
        return EMBED_CALL(help_refused, CommandHelpWhyCtx, .err_msg = args->err_msg,
                          .id = "command-line-run.no-imp-names-what", .title = title, .word = args->words[1],
                          .first = first, .command = "");
    }
    int console = cell->item.console;
    unsigned int used = 2u;
    for (;; used += 1u)
    {
        mmgr_line_ch(&usage, ' ');
        mmgr_line_put(&usage, cell->item.command);
        mmgr_line_ch(&id, '.');
        mmgr_line_put(&id, cell->item.command);
        if ((used >= args->count) || (cell->item.list == 0u))
        {
            break;
        }
        // the chain so far starts after "imp " in the usage
        (void)mmgr_line_finish(&usage);
        if (!EMBED_CALL(commands_menu.item_command, CommandsMenuCfg, .list = cell->item.list,
                        .word_text = args->words[used], .item = &cell->item))
        {
            return EMBED_CALL(help_refused, CommandHelpWhyCtx, .err_msg = args->err_msg,
                              .id = "command-line-run.no-subcommand", .title = "", .word = args->words[used],
                              .first = first, .command = cell->usage + 4);
        }
        console = console || cell->item.console;
    }
    (void)mmgr_line_finish(&usage);
    (void)mmgr_line_finish(&id);
    cell->item.console = console;
    EMBED_CALL(help_command, CommandLineHelpCtx, .out = args->out, .cell = cell);
    return COMMAND_HELP_WRITTEN;
}

int command_help_own(const CommandHelpCfg *args)
{
    unsigned int menu = 0u;
    CommandLineItem item;
    return EMBED_CALL(commands_word.menu_by_name, CommandsWordCfg, .word_text = "help", .menu_pointer = &menu) &&
           EMBED_CALL(commands_menu.menu_command, CommandsMenuCfg, .menu = menu, .word_text = args->word,
                      .item = &item);
}

int command_help(const CommandHelpCfg *args)
{
    if ((args->count == 1u) &&
        cellul.eq(&(CatenaFinitaCfg){.src = args->words[0], .other = "--all", .cap = POOL_BYTES}))
    {
        EMBED_CALL(command_line_out_err_msg_shell_internal.help, CommandLineOutErrMsgShellCtx, .out = args->out);
        return COMMAND_HELP_WRITTEN;
    }
    CliHelpCell *const cell = help_cell_alloc();
    if (cell == EMBED_NULL)
    {
        return COMMAND_HELP_REFUSED;
    }
    int answer = COMMAND_HELP_WRITTEN;
    if (args->count > 0u)
    {
        answer = help_words(args, cell);
    }
    else
    {
        mmgr_line_put(args->out, command_line_message("command-line-help.intro"));
        mmgr_line_ch(args->out, '\n');
        (void)EMBED_CALL(help_table, CommandLineHelpCtx, .out = args->out, .cell = cell, .rows = help_index);
        mmgr_line_put(args->out, command_line_message("command-line-help.footer-root"));
        EMBED_CALL(help_told, CommandLineHelpCtx, .out = args->out, .words = "command-help.run");
    }
    g_platform_guard->buf_release(cell, g_command_line_owner);
    return answer;
}

void command_line_keys(void)
{
    for (unsigned int menu = 0u; menu < command_line_menus(); menu += 1u)
    {
        const unsigned int total = menu_items_count(&(MenusCfg){.menu = menu});
        CommandLineItem *const rows = command_line_items_alloc(&(MenusCfg){.count = total});
        const unsigned int items = (rows != EMBED_NULL)
                                       ? EMBED_CALL(commands_menu_capacity.menu_items, CommandsMenuCapacityCfg,
                                                    .menu = menu, .items = rows, .capacity = total)
                                       : 0u;
        unsigned long long pad = 0ULL;
        unsigned int count = 0u;
        for (unsigned int at = 0u; at < items; at += 1u)
        {
            if (rows[at].keys[0] != '\0')
            {
                const unsigned long long characters =
                    EMBED_CALL(text_size_byte.characters, TextSizeByteCfg, .text = rows[at].label,
                               .size = cellul.len(&(CatenaFinitaCfg){.src = rows[at].label, .cap = POOL_BYTES}));
                pad = (characters > pad) ? characters : pad;
                count += 1u;
            }
        }
        if (count == 0u)
        {
            items_release(&(MenusCfg){.items = rows});
            continue;
        }
        char title[LABEL_MAX_LEN];
        EMBED_CALL(commands_menu_title.menu_title, CommandsMenuTitleCfg, .menu = menu, .title = title);
        EMBED_CALL(command_line_internal.out, CommandLineCommandLineCtx, .text = title);
        for (unsigned int at = 0u; at < items; at += 1u)
        {
            if (rows[at].keys[0] == '\0')
            {
                continue;
            }
            char line[LABEL_MAX_LEN * 3u];
            VerbaLinea row = {line, EMBED_SIZEOF(line), 0ULL};
            mmgr_line_put(&row, "  ");
            mmgr_line_put(&row, rows[at].label);
            for (unsigned long long characters =
                     EMBED_CALL(text_size_byte.characters, TextSizeByteCfg, .text = rows[at].label,
                                .size = cellul.len(&(CatenaFinitaCfg){.src = rows[at].label, .cap = POOL_BYTES}));
                 characters < pad; characters += 1ULL)
            {
                mmgr_line_ch(&row, ' ');
            }
            mmgr_line_put(&row, "  ");
            mmgr_line_put(&row, rows[at].keys);
            EMBED_CALL(command_line_text_size_internal.out_line, CommandLineTextSizeCtx, .text = line,
                       .size = mmgr_line_ok(&row) ? row.at : 0ULL);
        }
        items_release(&(MenusCfg){.items = rows});
    }
}

// What one call of command_line_next_words works in, a cell of the temporary tier that the call takes and gives back
typedef struct
{
    unsigned int list_result[LINE_JOBS];
} CliNextWordsCell;

// command_line_next_words, working in `cell`
static void cli_next_words_with(const CommandLineNamedCtx *args, CliNextWordsCell *cell)
{
    const char *named = args->named;
    unsigned int menu = 0u;
    if (!EMBED_CALL(commands_word.menu_by_name, CommandsWordCfg, .word_text = args->menu_word, .menu_pointer = &menu))
    {
        return;
    }
    const unsigned int total = menu_items_count(&(MenusCfg){.menu = menu});
    CommandLineItem *const rows = command_line_items_alloc(&(MenusCfg){.count = total});
    const unsigned int items = (rows != EMBED_NULL)
                                   ? EMBED_CALL(commands_menu_capacity.menu_items, CommandsMenuCapacityCfg,
                                                .menu = menu, .items = rows, .capacity = total)
                                   : 0u;
    for (unsigned int at = 0u; at < items; at += 1u)
    {
        EMBED_CALL(command_line_internal.out, CommandLineCommandLineCtx, .text = rows[at].command);
    }
    items_release(&(MenusCfg){.items = rows});
    // the word help takes a menu too
    if (cellul.eq(&(CatenaFinitaCfg){.src = args->menu_word, .other = "help", .cap = POOL_BYTES}))
    {
        for (unsigned int at = 0u; at < command_line_menus(); at += 1u)
        {
            char word_text[LABEL_MAX_LEN];
            EMBED_CALL(commands_menu_word.menu_word, CommandsMenuWordCfg, .menu = at, .word_out = word_text);
            EMBED_CALL(command_line_internal.out, CommandLineCommandLineCtx, .text = word_text);
        }
    }
    char group[1][LABEL_MAX_LEN];
    char root_text[PATH_MAX_LEN];
    char why[1024];
    VerbaLinea err_msg = {why, EMBED_SIZEOF(why), 0ULL};
    if ((EMBED_CALL(commands_menu_groups.menu_groups, CommandsMenuGroupsCfg, .menu = menu, .groups = group,
                    .capacity = 1u) == 0u) ||
        !EMBED_CALL(command_line_named.tree, CommandLineNamedCfg, .named = named, .root = root_text,
                    .err_msg = &err_msg))
    {
        return;
    }
    const Catalog *const catalog =
        EMBED_CALL(command_line_word_internal.catalog, CommandLineWordCtx, .root = root_text);
    const unsigned int count = EMBED_CALL(command_line_catalog_menu_internal.menu_jobs, CommandLineCatalogMenuCtx,
                                          .catalog = catalog, .menu = menu, .list_entries = cell->list_result);
    char split[LABEL_MAX_LEN];
    EMBED_CALL(commands_menu_split.menu_split, CommandsMenuSplitCfg, .menu = menu, .split = split);
    char subject[NAME_MAX_LEN];
    char last[NAME_MAX_LEN];
    for (unsigned int at = 0u; at < count; at += 1u)
    {
        if (split[0] == '\0')
        {
            EMBED_CALL(command_line_internal.out, CommandLineCommandLineCtx,
                       .text = EMBED_CALL(catalog_text_table.at, CatalogTextCfg, .catalog_read = catalog,
                                          .text_u32 = catalog->job[cell->list_result[at]].id));
            continue;
        }
        EMBED_CALL(command_line_catalog_job_internal.job_subject, CommandLineCatalogJobCtx, .catalog = catalog,
                   .job = cell->list_result[at], .subject = subject);
        if ((at == 0u) || (!cellul.eq(&(CatenaFinitaCfg){.src = subject, .other = last, .cap = POOL_BYTES})))
        {
            EMBED_CALL(command_line_internal.out, CommandLineCommandLineCtx, .text = subject);
        }
        memor.cpy(&(MemoriaCfg){.dst = last, .src = subject, .bytes = EMBED_SIZEOF(last)});
    }
}

void command_line_next_words(const CommandLineNamedCtx *args)
{
    CliNextWordsCell *const cell = g_platform_guard->temporary_buf_alloc(EMBED_SIZEOF(*cell), g_command_line_owner);
    if (cell == EMBED_NULL)
    {
        return;
    }
    // the record starts zero, as the statics that it holds did
    memor.set(&(MemoriaCfg){.dst = cell, .val = 0, .bytes = EMBED_SIZEOF(*cell)});
    cli_next_words_with(args, cell);
    g_platform_guard->buf_release(cell, g_command_line_owner);
}

// the first words, every menu's then the command line's own, joined by spaces. Where `quoted` is 1, the call quotes
// each for PowerShell and joins them by a comma and a space
EMBED_INLINE void help_first(const CommandLineHelpCtx *args)
{
    const unsigned int count = command_line_rows_count(&(MenusCfg){.list = line_list()});
    CommandLineItem *const own_rows = command_line_items_alloc(&(MenusCfg){.count = count});
    const unsigned int own =
        (own_rows != EMBED_NULL)
            ? command_line_menu_rows(&(MenusCfg){.list = line_list(), .items = own_rows, .capacity = count})
            : 0u;
    const char *const between = args->quoted ? ", " : " ";
    const char *const quote = args->quoted ? "'" : "";
    for (unsigned int menu = 0u; menu < command_line_menus(); menu += 1u)
    {
        char word_text[LABEL_MAX_LEN];
        EMBED_CALL(commands_menu_word.menu_word, CommandsMenuWordCfg, .menu = menu, .word_out = word_text);
        mmgr_line_put(args->out, (menu > 0u) ? between : "");
        mmgr_line_put(args->out, quote);
        mmgr_line_put(args->out, word_text);
        mmgr_line_put(args->out, quote);
    }
    for (unsigned int at = 0u; at < own; at += 1u)
    {
        mmgr_line_put(args->out, ((at > 0u) || (command_line_menus() > 0u)) ? between : "");
        mmgr_line_put(args->out, quote);
        mmgr_line_put(args->out, own_rows[at].command);
        mmgr_line_put(args->out, quote);
    }
    items_release(&(MenusCfg){.items = own_rows});
}

// the bash script
EMBED_INLINE void help_bash(const CommandLineHelpCtx *args)
{
    mmgr_line_put(args->out, "_imp() {\n  local cur=${COMP_WORDS[COMP_CWORD]}\n  if [ \"$COMP_CWORD\" -eq 1 ]; then\n"
                             "    COMPREPLY=($(compgen -W \"");
    EMBED_CALL(help_first, CommandLineHelpCtx, .out = args->out, .quoted = 0);
    mmgr_line_put(args->out, "\" -- \"$cur\"))\n  else\n    COMPREPLY=($(compgen -W \"$(imp __words "
                             "\"${COMP_WORDS[1]}\" 2>/dev/null)\" -- \"$cur\"))\n  fi\n}\n"
                             "complete -o default -F _imp imp\n");
}

int command_line_completions(const CommandLineOutErrMsgShellCtx *args)
{
    if (cellul.eq(&(CatenaFinitaCfg){.src = args->shell, .other = "bash", .cap = POOL_BYTES}))
    {
        EMBED_CALL(help_bash, CommandLineHelpCtx, .out = args->out);
        return 1;
    }
    if (cellul.eq(&(CatenaFinitaCfg){.src = args->shell, .other = "zsh", .cap = POOL_BYTES}))
    {
        mmgr_line_put(args->out, "autoload -U +X bashcompinit && bashcompinit\n");
        EMBED_CALL(help_bash, CommandLineHelpCtx, .out = args->out);
        return 1;
    }
    if (cellul.eq(&(CatenaFinitaCfg){.src = args->shell, .other = "fish", .cap = POOL_BYTES}))
    {
        mmgr_line_put(args->out, "complete -c imp -n __fish_use_subcommand -a \"");
        EMBED_CALL(help_first, CommandLineHelpCtx, .out = args->out, .quoted = 0);
        mmgr_line_put(args->out, "\"\ncomplete -c imp -n 'not __fish_use_subcommand' -a "
                                 "'(imp __words (commandline -opc)[2])'\n");
        return 1;
    }
    if (cellul.eq(&(CatenaFinitaCfg){.src = args->shell, .other = "powershell", .cap = POOL_BYTES}))
    {
        mmgr_line_put(args->out, "Register-ArgumentCompleter -Native -CommandName imp -ScriptBlock {\n"
                                 "  param($word, $ast, $at)\n"
                                 "  $given = @($ast.CommandElements | ForEach-Object { $_.ToString() })\n"
                                 "  if ($given.Count -le 1 -or ($given.Count -eq 2 -and $word)) { $all = @(");
        EMBED_CALL(help_first, CommandLineHelpCtx, .out = args->out, .quoted = 1);
        mmgr_line_put(args->out,
                      ") } else { $all = @(& imp __words $given[1]) }\n"
                      "  $all | Where-Object { $_ -like \"$word*\" } | ForEach-Object { "
                      "[System.Management.Automation.CompletionResult]::new($_, $_, 'ParameterValue', $_) }\n"
                      "}\n");
        return 1;
    }
    command_line_message_put(&(MessageCfg){.id = "command-line-help.impero-no-completions-bash",
                                           .out = args->err_msg,
                                           .names = (const char *const[]){"shell"},
                                           .values = (const char *const[]){args->shell},
                                           .count = 1u});
    return 0;
}

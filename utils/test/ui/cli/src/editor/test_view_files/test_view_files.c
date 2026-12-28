// tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
// SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
// test_view_files.c: the cases of one source, named below.
// Each function of the source gets a case that shows what it does. The source:
// ui/cli/src/editor/view_files.c
//
// A text that an edit makes long moves into the pages of its file. The edits that its file does not have go with it. An
// undo, a save and a next edit then work as they did before. A text with no file that the pages can read stays whole
#include "base/callback_cfg/callback_cfg.h"
#include "base/pool/pool.h"
#include "includes/develop/editor/view.h"
#include "platform/platform.h"
#include "text/document/document.h"
#include "text/text.h"
#include "ui/cli/src/editor/pages.h"
#include "ui/cli/src/editor/view_edits.h"
#include "utils/test/src/ui/cli/unit/support/cli_unity.h"

// the folder that the program has open, which a suite sets here
static const char *s_root_given;

static const char *root_given(void)
{
    return s_root_given;
}

// the text that the clipboard of a case has, its bytes, and the bytes after which the other program stops
static const char *s_clipboard;
static unsigned long long s_clipboard_size;
static unsigned long long s_clipboard_stop;

// the bytes of one piece of that clipboard. No line of a case ends at a piece, and thus an edit cuts inside of one
#define CLIPBOARD_GIVEN 1000003ULL

static int clipboard_given(const ClipboardEachCtx *args)
{
    for (unsigned long long at = 0ULL; at < s_clipboard_size;)
    {
        const unsigned long long left = s_clipboard_size - at;
        const unsigned long long size = (left < CLIPBOARD_GIVEN) ? left : CLIPBOARD_GIVEN;
        if ((at >= s_clipboard_stop) ||
            !args->each(&(ClipboardPiece){.bytes = s_clipboard + at, .size = size, .context = args->context}))
        {
            return 0;
        }
        at += size;
    }
    return 1;
}

// the clipboard of a case gives no units, as one with a text past their bound does
static const unsigned short *units_given(const ClipboardUnitsCtx *args)
{
    *args->count_out = 0ULL;
    return EMBED_NULL;
}

#define command_line_root root_given
#define clipboard_units_open units_given
#define clipboard_text_each clipboard_given
// the source under test asks for the folder of the program and for the clipboard, and this suite gives its own
#include "ui/cli/src/editor/view.c" // NOLINT(bugprone-suspicious-include)
#undef clipboard_text_each
#undef clipboard_units_open
#undef command_line_root

// the most bytes of a text here, past the bound of one edit of a put
#define TEXT_MAX (48ULL << 20u)

static char s_folder[PATH_MAX_LEN];

static char s_why[ERR_MSG_MAX_LEN];

// the text that a case pastes, the text that it wants, and the text that its file has
static char s_pasted[TEXT_MAX];
static char s_wanted[TEXT_MAX];
static char s_saved[TEXT_MAX];

void setUp(void)
{
    cli_unity_begun();
    cli_unity_folder("build/view_files_tree", s_folder);
    s_root_given = s_folder;
    s_why[0] = '\0';
}

void tearDown(void)
{
    while (editor_view_count() != 0u)
    {
        view_file_close(&(ViewAtCfg){.at = 0u});
    }
}

// the file `name` with `text` open as a view. Its key goes into `key`
static void opened(const char *name, const char *text, char *key)
{
    VerbaLinea err_msg = {s_why, EMBED_SIZEOF(s_why), 0ULL};
    cli_unity_file(s_folder, name, text);
    const int at = view_file_open(s_folder, name, 20u, 80u, EMBED_NULL, &err_msg);
    (void)mmgr_line_finish(&err_msg);
    TEST_ASSERT_TRUE_MESSAGE(at >= 0, s_why);
    TEST_ASSERT_TRUE(editor_view_key(&(ViewAtCfg){.at = (unsigned int)at, .key_out = key}));
}

// whether the view under `key` took the input
static int took(const char *key, const ViewInput *input)
{
    VerbaLinea err_msg = {s_why, EMBED_SIZEOF(s_why), 0ULL};
    const int taken = EMBED_CALL(view_input_table.input, ViewInputCfg, .key = key, .input = input, .err_msg = &err_msg);
    (void)mmgr_line_finish(&err_msg);
    return taken;
}

static int typed(const char *key, const char *text, unsigned long long length)
{
    const ViewInput input = {.type = VIEW_TEXT, .text = text, .length = length};
    return took(key, &input);
}

// `lines` numbered lines at s_pasted, the last with no line end. The return is their bytes
static unsigned long long pasted_lines(unsigned int lines)
{
    VerbaLinea line = {s_pasted, TEXT_MAX, 0ULL};
    for (unsigned int at = 0u; at < lines; at += 1u)
    {
        mmgr_line_put(&line, (at != 0u) ? "\nline " : "line ");
        mmgr_line_decimal(&line, at, 7u);
        mmgr_line_put(&line, " of the long text, caf\xc3\xa9 \xe4\xb8\x96 \xf0\x9f\x98\x80");
    }
    return mmgr_line_finish(&line);
}

// the view under `key` saved, and the bytes of its file the `size` bytes at `wanted`
static void saved_as(const char *key, const char *name, const char *wanted, unsigned long long size)
{
    char full[PATH_MAX_LEN];
    unsigned long long read = 0ULL;
    VerbaLinea err_msg = {s_why, EMBED_SIZEOF(s_why), 0ULL};
    EMBED_CALL(root_internal.full, JupyterRootCtx, .root = s_folder, .relative = name, .joined = full);
    const int saved = EMBED_CALL(view_save_table.save, ViewSaveCfg, .key = key, .full = full, .err_msg = &err_msg);
    (void)mmgr_line_finish(&err_msg);
    TEST_ASSERT_TRUE_MESSAGE(saved, s_why);
    TEST_ASSERT_TRUE(platform_file_read(full, (unsigned char *)s_saved, TEXT_MAX, &read));
    TEST_ASSERT_EQUAL_UINT64(size, read);
    TEST_ASSERT_TRUE(memor.cmp(&(MemoriaCfg){.src = s_saved, .other = wanted, .bytes = size}) == 0);
}

// `lines` lines pasted after an edit that the file does not have, then saved, taken back, and typed on
static void paste_goes_in(const char *name, unsigned int lines)
{
    char key[NAME_MAX_LEN];
    opened(name, "one\ntwo\nthree\n", key);
    const ViewInput end = {.type = VIEW_POSITION, .row = 3ULL, .column = 0ULL};
    TEST_ASSERT_TRUE(took(key, &end));
    TEST_ASSERT_TRUE(typed(key, "four ", 5ULL));
    const unsigned long long size = pasted_lines(lines);
    TEST_ASSERT_TRUE_MESSAGE(typed(key, s_pasted, size), s_why);
    VerbaLinea wanted = {s_wanted, TEXT_MAX, 0ULL};
    mmgr_line_put(&wanted, "one\ntwo\nthree\nfour ");
    mmgr_line_put_n(&wanted, s_pasted, size);
    const unsigned long long whole = mmgr_line_finish(&wanted);
    DocumentMarks marks = {0ULL, 0, 0ULL, 0u, 0u};
    (void)document_marks(key, &marks);
    saved_as(key, name, s_wanted, whole);
    // the undo takes the paste alone, and the edit before it stays
    const ViewInput undo = {.type = EDITOR_VIEW_KEY, .name = "undo"};
    TEST_ASSERT_TRUE_MESSAGE(took(key, &undo), s_why);
    TEST_ASSERT_TRUE_MESSAGE(typed(key, "x", 1ULL), s_why);
    saved_as(key, name, "one\ntwo\nthree\nfour x", 20ULL);
}

void test_a_paste_past_the_bound_of_a_whole_text_goes_into_the_pages(void)
{
    paste_goes_in("long.txt", 110000u);
}

void test_a_paste_of_more_lines_than_the_store_colors_goes_in(void)
{
    paste_goes_in("lines.txt", 400000u);
}

void test_a_paste_past_the_bound_of_one_edit_of_a_put_goes_in(void)
{
    paste_goes_in("larger.txt", 900000u);
}

void test_a_span_of_a_paged_text_reads_as_its_lines(void)
{
    char key[NAME_MAX_LEN];
    opened("span.txt", "one\n", key);
    const unsigned long long size = pasted_lines(30000u);
    TEST_ASSERT_TRUE_MESSAGE(typed(key, s_pasted, size), s_why);
    // the span starts past a pair of units on its first line, and it ends inside its last line
    CliViewVimCfg span = {.key = key, .from = {2ULL, 39ULL}, .to = {20002ULL, 4ULL}};
    VerbaLinea read = {s_saved, TEXT_MAX, 0ULL};
    span.out = &read;
    cli_view_vim_span(&span);
    VerbaLinea wanted = {s_wanted, TEXT_MAX, 0ULL};
    const unsigned long long line = (size + 1ULL) / 30000ULL;
    mmgr_line_put_n(&wanted, s_pasted + (3ULL * line) - 1ULL, (19999ULL * line) + 5ULL);
    TEST_ASSERT_EQUAL_UINT64(wanted.at, read.at);
    TEST_ASSERT_EQUAL_UINT64(wanted.at, cli_view_vim_span_bytes(&span));
    TEST_ASSERT_TRUE(memor.cmp(&(MemoriaCfg){.src = s_saved, .other = s_wanted, .bytes = wanted.at}) == 0);
}

void test_a_frame_of_a_paged_text_keeps_the_record_of_its_colors(void)
{
    char key[NAME_MAX_LEN];
    opened("frame.txt", "one\n", key);
    TEST_ASSERT_TRUE_MESSAGE(typed(key, s_pasted, pasted_lines(30000u)), s_why);
    (void)view_frame_build(&(ViewAtCfg){.key = key});
    DocumentMarks before = {0ULL, 0, 0ULL, 0u, 0u};
    DocumentMarks after = {0ULL, 0, 0ULL, 0u, 0u};
    TEST_ASSERT_TRUE(document_marks(key, &before));
    TEST_ASSERT_TRUE(before.paged);
    (void)view_frame_build(&(ViewAtCfg){.key = key});
    TEST_ASSERT_TRUE(document_marks(key, &after));
    TEST_ASSERT_EQUAL_UINT64(before.serial, after.serial);
}

void test_a_text_with_no_file_stays_whole(void)
{
    char key[NAME_MAX_LEN];
    char full[PATH_MAX_LEN];
    opened("gone.txt", "one\n", key);
    EMBED_CALL(root_internal.full, JupyterRootCtx, .root = s_folder, .relative = "gone.txt", .joined = full);
    TEST_ASSERT_TRUE(platform_file_removed(full));
    TEST_ASSERT_FALSE(view_file_paged(
        &(ViewFilePagedCfg){.root = s_folder, .path = "gone.txt", .key = key, .from = 0ULL, .to = 20ULL}));
    TEST_ASSERT_TRUE(typed(key, "two ", 4ULL));
    EditorShape shape;
    TEST_ASSERT_TRUE(EMBED_CALL(document_text.shape, DocumentTextCfg, .key = key, .shape = &shape));
    TEST_ASSERT_EQUAL_UINT64(2ULL, shape.lines);
}

// the clipboard with `size` bytes at `text`, whose program stops after `stop` of them
static void clipboard_has(const char *text, unsigned long long size, unsigned long long stop)
{
    s_clipboard = text;
    s_clipboard_size = size;
    s_clipboard_stop = stop;
}

// the bytes of the shadow of the file `name`
static unsigned long long shadow_bytes(const char *name)
{
    char beside[NAME_MAX_LEN];
    char full[PATH_MAX_LEN];
    unsigned long long size = 0ULL;
    VerbaLinea line = {beside, EMBED_SIZEOF(beside), 0ULL};
    mmgr_line_ch(&line, '.');
    mmgr_line_put(&line, name);
    mmgr_line_put(&line, ".~");
    TEST_ASSERT_NOT_EQUAL(0ULL, mmgr_line_finish(&line));
    EMBED_CALL(root_internal.full, JupyterRootCtx, .root = s_folder, .relative = beside, .joined = full);
    TEST_ASSERT_TRUE(platform_file_size(full, &size));
    return size;
}

void test_a_paste_of_many_edits_is_one_step_of_undo_and_of_redo_after_a_save(void)
{
    char key[NAME_MAX_LEN];
    opened("pasted.txt", "one\n", key);
    const ViewInput end = {.type = VIEW_POSITION, .row = 1ULL, .column = 0ULL};
    TEST_ASSERT_TRUE(took(key, &end));
    TEST_ASSERT_TRUE(typed(key, "two ", 4ULL));
    const unsigned long long size = pasted_lines(700000u);
    TEST_ASSERT_TRUE(size > (3ULL * VIEW_PASTE_EDIT));
    clipboard_has(s_pasted, size, size);
    const ViewInput paste = {.type = EDITOR_VIEW_KEY, .name = "paste"};
    const ViewInput undo = {.type = EDITOR_VIEW_KEY, .name = "undo"};
    const ViewInput redo = {.type = EDITOR_VIEW_KEY, .name = "redo"};
    TEST_ASSERT_TRUE_MESSAGE(took(key, &paste), s_why);
    VerbaLinea wanted = {s_wanted, TEXT_MAX, 0ULL};
    mmgr_line_put(&wanted, "one\ntwo ");
    mmgr_line_put_n(&wanted, s_pasted, size);
    const unsigned long long whole = mmgr_line_finish(&wanted);
    saved_as(key, "pasted.txt", s_wanted, whole);
    const unsigned long long shadow = shadow_bytes("pasted.txt");
    TEST_ASSERT_TRUE(shadow >= size);
    // the shadow has the text already, and each redo adds the first line and the last line of each edit alone
    for (unsigned int turn = 0u; turn < 3u; turn += 1u)
    {
        TEST_ASSERT_TRUE_MESSAGE(took(key, &undo), s_why);
        saved_as(key, "pasted.txt", "one\ntwo ", 8ULL);
        TEST_ASSERT_TRUE_MESSAGE(took(key, &redo), s_why);
        saved_as(key, "pasted.txt", s_wanted, whole);
    }
    TEST_ASSERT_TRUE(shadow_bytes("pasted.txt") < (shadow + 4096ULL));
}

void test_a_paste_whose_program_stops_leaves_no_part_of_it(void)
{
    char key[NAME_MAX_LEN];
    opened("stopped.txt", "one\n", key);
    const ViewInput end = {.type = VIEW_POSITION, .row = 1ULL, .column = 0ULL};
    TEST_ASSERT_TRUE(took(key, &end));
    TEST_ASSERT_TRUE(typed(key, "two ", 4ULL));
    const unsigned long long size = pasted_lines(700000u);
    const ViewInput paste = {.type = EDITOR_VIEW_KEY, .name = "paste"};
    // the program stops in the first edit, and then after more of them
    clipboard_has(s_pasted, size, 2ULL << 20u);
    TEST_ASSERT_FALSE(took(key, &paste));
    TEST_ASSERT_NOT_EQUAL(0, s_why[0]);
    clipboard_has(s_pasted, size, 3ULL * VIEW_PASTE_EDIT);
    TEST_ASSERT_FALSE(took(key, &paste));
    TEST_ASSERT_NOT_EQUAL(0, s_why[0]);
    saved_as(key, "stopped.txt", "one\ntwo ", 8ULL);
    // the step of the paste is no step to redo, and the edit before it still goes back
    const ViewInput redo = {.type = EDITOR_VIEW_KEY, .name = "redo"};
    (void)took(key, &redo);
    saved_as(key, "stopped.txt", "one\ntwo ", 8ULL);
    const ViewInput undo = {.type = EDITOR_VIEW_KEY, .name = "undo"};
    TEST_ASSERT_TRUE_MESSAGE(took(key, &undo), s_why);
    saved_as(key, "stopped.txt", "one\n", 4ULL);
}

void test_a_paste_with_no_units_at_two_cursors_gives_its_reason_and_an_empty_one_gives_none(void)
{
    char key[NAME_MAX_LEN];
    opened("cursors.txt", "one\ntwo\n", key);
    const ViewInput below = {.type = EDITOR_VIEW_KEY, .name = "cursor-below"};
    TEST_ASSERT_TRUE(took(key, &below));
    const ViewInput paste = {.type = EDITOR_VIEW_KEY, .name = "paste"};
    clipboard_has("", 0ULL, 0ULL);
    TEST_ASSERT_TRUE(took(key, &paste));
    TEST_ASSERT_EQUAL(0, s_why[0]);
    clipboard_has("three", 5ULL, 5ULL);
    TEST_ASSERT_FALSE(took(key, &paste));
    TEST_ASSERT_NOT_EQUAL(0, s_why[0]);
    // both cursors stay, and the text has no part of the paste
    TEST_ASSERT_TRUE(typed(key, "x", 1ULL));
    saved_as(key, "cursors.txt", "xone\nxtwo\n", 10ULL);
}

// the file `name` has `copies` of the `size` bytes at s_pasted, one after the other
static void file_has_copies(const char *name, unsigned long long size, unsigned int copies)
{
    char full[PATH_MAX_LEN];
    unsigned long long whole = 0ULL;
    EMBED_CALL(root_internal.full, JupyterRootCtx, .root = s_folder, .relative = name, .joined = full);
    TEST_ASSERT_TRUE(platform_file_size(full, &whole));
    TEST_ASSERT_EQUAL_UINT64(size * copies, whole);
    for (unsigned int copy = 0u; copy < copies; copy += 1u)
    {
        unsigned long long read = 0ULL;
        TEST_ASSERT_TRUE(platform_file_read_at(full, size * copy, s_saved, size, &read));
        TEST_ASSERT_EQUAL_UINT64(size, read);
        TEST_ASSERT_TRUE(memor.cmp(&(MemoriaCfg){.src = s_saved, .other = s_pasted, .bytes = size}) == 0);
    }
}

// the view under `key` saved to its file `name`
static void saved(const char *key, const char *name)
{
    char full[PATH_MAX_LEN];
    VerbaLinea err_msg = {s_why, EMBED_SIZEOF(s_why), 0ULL};
    EMBED_CALL(root_internal.full, JupyterRootCtx, .root = s_folder, .relative = name, .joined = full);
    const int done = EMBED_CALL(view_save_table.save, ViewSaveCfg, .key = key, .full = full, .err_msg = &err_msg);
    (void)mmgr_line_finish(&err_msg);
    TEST_ASSERT_TRUE_MESSAGE(done, s_why);
}

void test_a_delete_past_the_room_of_a_cell_goes_out_and_comes_back(void)
{
    char key[NAME_MAX_LEN];
    opened("taken.txt", "", key);
    unsigned long long size = pasted_lines(800000u);
    s_pasted[size] = '\n';
    size += 1ULL;
    clipboard_has(s_pasted, size, size);
    const ViewInput paste = {.type = EDITOR_VIEW_KEY, .name = "paste"};
    const ViewInput all = {.type = EDITOR_VIEW_KEY, .name = "select-all"};
    const ViewInput undo = {.type = EDITOR_VIEW_KEY, .name = "undo"};
    const ViewInput redo = {.type = EDITOR_VIEW_KEY, .name = "redo"};
    TEST_ASSERT_TRUE_MESSAGE(took(key, &paste), s_why);
    TEST_ASSERT_TRUE_MESSAGE(took(key, &paste), s_why);
    TEST_ASSERT_TRUE_MESSAGE(took(key, &paste), s_why);
    // more than the temporary tier of the pool takes in one cell
    TEST_ASSERT_TRUE((3ULL * size) > (80ULL << 20u));
    saved(key, "taken.txt");
    file_has_copies("taken.txt", size, 3u);
    TEST_ASSERT_TRUE(took(key, &all));
    TEST_ASSERT_TRUE_MESSAGE(typed(key, "z", 1ULL), s_why);
    saved_as(key, "taken.txt", "z", 1ULL);
    TEST_ASSERT_TRUE_MESSAGE(took(key, &undo), s_why);
    saved(key, "taken.txt");
    file_has_copies("taken.txt", size, 3u);
    TEST_ASSERT_TRUE_MESSAGE(took(key, &redo), s_why);
    saved_as(key, "taken.txt", "z", 1ULL);
}

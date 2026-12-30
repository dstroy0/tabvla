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
#include "platform/platform_services.h"
#include "platform/posix/linux/linux_kernel.h"
#include "ui/cli/src/editor/document_calls.h"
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
// the bytes after which the program waits until the gate opens, 0 for no wait
static unsigned long long s_clipboard_wait;
static embed_atomic_u32 s_clipboard_shut;

// The bytes of one piece of that clipboard. No line of a case ends at a piece, and thus an edit cuts inside of one. A
// piece ends at a character, as the call promises
#define CLIPBOARD_GIVEN 1000003ULL

static int clipboard_given(const ClipboardEachCtx *args)
{
    for (unsigned long long at = 0ULL; at < s_clipboard_size;)
    {
        while ((s_clipboard_wait != 0ULL) && (at >= s_clipboard_wait) && (EMBED_ATOMIC_LOAD(&s_clipboard_shut) != 0u))
        {
            EMBED_CALL(query_milliseconds_internal.pause, QueryMillisecondsCtx, .milliseconds = 1u);
        }
        const unsigned long long left = s_clipboard_size - at;
        unsigned long long size = (left < CLIPBOARD_GIVEN) ? left : CLIPBOARD_GIVEN;
        // Explicit cast reads the char as its byte
        while ((size < left) && (((unsigned char)s_clipboard[at + size] & 0xc0u) == 0x80u))
        {
            size -= 1ULL;
        }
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
    // the first byte that differs, or the size
    unsigned long long same = 0ULL;
    while ((same < size) && (s_saved[same] == wanted[same]))
    {
        same += 1ULL;
    }
    if (same != size)
    {
        // the bytes round the first that differs, each as it is and then as it must be
        VerbaLinea told = {s_why, EMBED_SIZEOF(s_why), 0ULL};
        mmgr_line_put(&told, "byte ");
        mmgr_line_decimal(&told, same, 1u);
        for (unsigned long long at = (same > 6ULL) ? (same - 6ULL) : 0ULL; at < (same + 6ULL); at += 1ULL)
        {
            mmgr_line_put(&told, " ");
            mmgr_line_decimal(&told, (unsigned char)s_saved[at], 1u);
            mmgr_line_put(&told, "/");
            mmgr_line_decimal(&told, (unsigned char)wanted[at], 1u);
        }
        (void)mmgr_line_finish(&told);
        TEST_FAIL_MESSAGE(s_why);
    }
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

// the path of the shadow of the file `name` into the PATH_MAX_LEN bytes at `full`
static void shadow_path(const char *name, char *full)
{
    char beside[NAME_MAX_LEN];
    VerbaLinea line = {beside, EMBED_SIZEOF(beside), 0ULL};
    mmgr_line_ch(&line, '.');
    mmgr_line_put(&line, name);
    mmgr_line_put(&line, ".~");
    TEST_ASSERT_NOT_EQUAL(0ULL, mmgr_line_finish(&line));
    EMBED_CALL(root_internal.full, JupyterRootCtx, .root = s_folder, .relative = beside, .joined = full);
}

// the bytes of the shadow of the file `name`
static unsigned long long shadow_bytes(const char *name)
{
    char full[PATH_MAX_LEN];
    unsigned long long size = 0ULL;
    shadow_path(name, full);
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

// a paste of `size` bytes at s_pasted begun in the view under `key`, whose program waits after two cells of text
static void paste_begun(const char *key, unsigned long long size, unsigned long long stop)
{
    const ViewInput paste = {.type = EDITOR_VIEW_KEY, .name = "paste"};
    clipboard_has(s_pasted, size, stop);
    s_clipboard_wait = 2ULL * VIEW_PASTE_EDIT;
    EMBED_ATOMIC_STORE(&s_clipboard_shut, 1u);
    view_paste_later(1);
    const int taken = took(key, &paste);
    view_paste_later(0);
    TEST_ASSERT_TRUE_MESSAGE(taken, s_why);
    TEST_ASSERT_TRUE(view_paste_going() >= VIEW_PASTE_EDIT);
}

// the bytes of the paste waited for until it has `size` of them
static void paste_came(unsigned long long size)
{
    for (unsigned int turn = 0u; (view_paste_bytes() < size) && (turn < 20000u); turn += 1u)
    {
        EMBED_CALL(query_milliseconds_internal.pause, QueryMillisecondsCtx, .milliseconds = 1u);
    }
    TEST_ASSERT_TRUE(view_paste_bytes() >= size);
}

// the gate opened, and the steps run until the paste ended. Its reason goes into s_why
static void paste_ended(void)
{
    VerbaLinea err_msg = {s_why, EMBED_SIZEOF(s_why), 0ULL};
    EMBED_ATOMIC_STORE(&s_clipboard_shut, 0u);
    unsigned int turn = 0u;
    while (view_paste_step(&err_msg) && (turn < 20000u))
    {
        EMBED_CALL(query_milliseconds_internal.pause, QueryMillisecondsCtx, .milliseconds = 1u);
        turn += 1u;
    }
    (void)mmgr_line_finish(&err_msg);
    s_clipboard_wait = 0ULL;
    TEST_ASSERT_TRUE(turn < 20000u);
    TEST_ASSERT_EQUAL_UINT64(0ULL, view_paste_going());
}

void test_a_long_paste_goes_in_where_it_began_while_the_edits_go_on(void)
{
    char key[NAME_MAX_LEN];
    opened("later.txt", "one\ntwo\nthree\n", key);
    const ViewInput at_two = {.type = VIEW_POSITION, .row = 1ULL, .column = 1ULL};
    const ViewInput start = {.type = VIEW_POSITION, .row = 0ULL, .column = 0ULL};
    const ViewInput undo = {.type = EDITOR_VIEW_KEY, .name = "undo"};
    const ViewInput redo = {.type = EDITOR_VIEW_KEY, .name = "redo"};
    TEST_ASSERT_TRUE(took(key, &at_two));
    const unsigned long long size = pasted_lines(700000u);
    paste_begun(key, size, size);
    paste_came(VIEW_PASTE_EDIT);
    // no part of the paste is in the text yet
    saved_as(key, "later.txt", "one\ntwo\nthree\n", 14ULL);
    // an undo and a redo before the place of the paste carry it as the edit does
    TEST_ASSERT_TRUE(took(key, &start));
    TEST_ASSERT_TRUE_MESSAGE(typed(key, "zero\n0", 6ULL), s_why);
    TEST_ASSERT_TRUE_MESSAGE(took(key, &undo), s_why);
    TEST_ASSERT_TRUE_MESSAGE(took(key, &redo), s_why);
    paste_ended();
    TEST_ASSERT_EQUAL_STRING("", s_why);
    VerbaLinea wanted = {s_wanted, TEXT_MAX, 0ULL};
    mmgr_line_put(&wanted, "zero\n0one\nt");
    mmgr_line_put_n(&wanted, s_pasted, size);
    mmgr_line_put(&wanted, "wo\nthree\n");
    const unsigned long long whole = mmgr_line_finish(&wanted);
    saved_as(key, "later.txt", s_wanted, whole);
    // the cursor stayed at the edit of the user, and one undo takes the paste alone
    TEST_ASSERT_TRUE_MESSAGE(took(key, &undo), s_why);
    saved_as(key, "later.txt", "zero\n0one\ntwo\nthree\n", 20ULL);
    TEST_ASSERT_TRUE_MESSAGE(took(key, &redo), s_why);
    saved_as(key, "later.txt", s_wanted, whole);
    TEST_ASSERT_TRUE_MESSAGE(took(key, &undo), s_why);
    TEST_ASSERT_TRUE_MESSAGE(took(key, &undo), s_why);
    saved_as(key, "later.txt", "one\ntwo\nthree\n", 14ULL);
}

void test_a_long_paste_takes_the_place_of_the_selection_and_the_text_typed_goes_after_it(void)
{
    char key[NAME_MAX_LEN];
    opened("selected.txt", "one\ntwo\n", key);
    const ViewInput all = {.type = EDITOR_VIEW_KEY, .name = "select-all"};
    const ViewInput end = {.type = VIEW_POSITION, .row = 2ULL, .column = 0ULL};
    const ViewInput undo = {.type = EDITOR_VIEW_KEY, .name = "undo"};
    TEST_ASSERT_TRUE(took(key, &all));
    const unsigned long long size = pasted_lines(700000u);
    paste_begun(key, size, size);
    TEST_ASSERT_TRUE(took(key, &end));
    TEST_ASSERT_TRUE_MESSAGE(typed(key, "after", 5ULL), s_why);
    paste_ended();
    TEST_ASSERT_EQUAL_STRING("", s_why);
    VerbaLinea wanted = {s_wanted, TEXT_MAX, 0ULL};
    mmgr_line_put_n(&wanted, s_pasted, size);
    mmgr_line_put(&wanted, "after");
    saved_as(key, "selected.txt", s_wanted, mmgr_line_finish(&wanted));
    TEST_ASSERT_TRUE_MESSAGE(took(key, &undo), s_why);
    saved_as(key, "selected.txt", "one\ntwo\nafter", 13ULL);
}

void test_escape_and_a_program_that_stops_leave_the_text_of_a_long_paste_out(void)
{
    char key[NAME_MAX_LEN];
    opened("left.txt", "one\n", key);
    const ViewInput escape = {.type = EDITOR_VIEW_KEY, .name = "Escape"};
    const unsigned long long size = pasted_lines(700000u);
    paste_begun(key, size, size);
    TEST_ASSERT_TRUE(took(key, &escape));
    TEST_ASSERT_EQUAL_UINT64(0ULL, view_paste_going());
    paste_ended();
    // the user knows why, and no reason comes
    TEST_ASSERT_EQUAL_STRING("", s_why);
    saved_as(key, "left.txt", "one\n", 4ULL);
    paste_begun(key, size, 3ULL * VIEW_PASTE_EDIT);
    paste_ended();
    TEST_ASSERT_NOT_EQUAL(0, s_why[0]);
    saved_as(key, "left.txt", "one\n", 4ULL);
    // the worker takes the next paste
    paste_begun(key, size, size);
    paste_ended();
    TEST_ASSERT_EQUAL_STRING("", s_why);
}

void test_a_view_that_closes_in_a_long_paste_lets_the_paste_go(void)
{
    char key[NAME_MAX_LEN];
    char full[PATH_MAX_LEN];
    unsigned long long size = 0ULL;
    opened("closed.txt", "one\n", key);
    const unsigned long long pasted = pasted_lines(700000u);
    paste_begun(key, pasted, pasted);
    view_close(&(ViewCfg){.key = key});
    TEST_ASSERT_EQUAL_UINT64(0ULL, view_paste_going());
    paste_ended();
    TEST_ASSERT_EQUAL_STRING("", s_why);
    EMBED_CALL(root_internal.full, JupyterRootCtx, .root = s_folder, .relative = "closed.txt", .joined = full);
    TEST_ASSERT_TRUE(platform_file_size(full, &size));
    TEST_ASSERT_EQUAL_UINT64(4ULL, size);
}

// the span from the row and the column `from` to `to` of the view under `key` selected
static void span_selected(const char *key, const Position from, const Position to)
{
    const ViewInput span = {.type = VIEW_CURSOR, .row = 0ULL, .from = from, .to = to};
    TEST_ASSERT_TRUE(took(key, &span));
}

// the wait for the index of the paged text `key`, as a worker takes no text before it
static void index_ended(const char *key)
{
    char shape[256];
    int indexed = 0;
    for (unsigned int turn = 0u; !indexed && (turn < 20000u); turn += 1u)
    {
        VerbaLinea err_msg = {s_why, EMBED_SIZEOF(s_why), 0ULL};
        VerbaLinea out = {shape, EMBED_SIZEOF(shape), 0ULL};
        TEST_ASSERT_TRUE(
            EMBED_CALL(cli_pages_path.shape, CliPagesPathCfg, .key = key, .out = &out, .err_msg = &err_msg));
        TEST_ASSERT_NOT_EQUAL(0ULL, mmgr_line_finish(&out));
        indexed = cellul.has(&(CatenaFinitaCfg){
            .src = shape, .cap = 256u, .other = "\"indexed\":true", .other_cap = PLATFORM_TEXT_TO_TERMINATOR});
        EMBED_CALL(query_milliseconds_internal.pause, QueryMillisecondsCtx, .milliseconds = indexed ? 0u : 1u);
    }
    TEST_ASSERT_TRUE(indexed);
}

// `text` typed over the selection, whose long text a worker must take
static void typed_with_worker(const char *key, const char *text, unsigned long long length)
{
    CliView copy;
    int stands_in = 0;
    TEST_ASSERT_TRUE_MESSAGE(typed(key, text, length), s_why);
    CliView *const view = EMBED_CALL(view_get, ViewCtx, .key = key, .copy = &copy);
    TEST_ASSERT_NOT_NULL(view);
    // a place that is the stand-in itself changes no step
    for (unsigned long long at = 1ULL; !stands_in && (at < 64ULL); at += 1ULL)
    {
        const PagesTakenPlace place = {.stand_in = (1ULL << 63u) | at, .table = (1ULL << 63u) | at};
        stands_in = view_taken_placed(view, &place);
    }
    TEST_ASSERT_TRUE(stands_in);
}

// a file of `lines` lines at s_pasted open in the view under `key`. The return is its bytes
static unsigned long long long_opened(const char *name, unsigned int lines, char *key)
{
    const unsigned long long size = pasted_lines(lines);
    s_pasted[size] = 0;
    opened(name, s_pasted, key);
    index_ended(key);
    return size;
}

// the byte of s_pasted that the line `line` starts at
static unsigned long long line_byte(unsigned long long line)
{
    unsigned long long at = 0ULL;
    for (unsigned long long passed = 0ULL; passed < line; at += 1ULL)
    {
        passed += (s_pasted[at] == '\n') ? 1ULL : 0ULL;
    }
    return at;
}

// the text at s_pasted with `text` in the place of the bytes from `from` to before `to`, into s_wanted
static unsigned long long wanted_with(unsigned long long size, unsigned long long from, unsigned long long to,
                                      const char *text)
{
    VerbaLinea wanted = {s_wanted, TEXT_MAX, 0ULL};
    mmgr_line_put_n(&wanted, s_pasted, from);
    mmgr_line_put(&wanted, text);
    mmgr_line_put_n(&wanted, s_pasted + to, size - to);
    return mmgr_line_finish(&wanted);
}

void test_a_long_delete_comes_back_while_its_worker_goes_on_and_after_a_save(void)
{
    char key[NAME_MAX_LEN];
    const unsigned long long size = long_opened("ring.txt", 700000u, key);
    const ViewInput undo = {.type = EDITOR_VIEW_KEY, .name = "undo"};
    const ViewInput redo = {.type = EDITOR_VIEW_KEY, .name = "redo"};
    const unsigned long long from = line_byte(10ULL) + 3ULL;
    const unsigned long long to = line_byte(699990ULL) + 2ULL;
    span_selected(key, (Position){10ULL, 3ULL}, (Position){699990ULL, 2ULL});
    typed_with_worker(key, "z", 1ULL);
    // the undo comes at once, and it waits for the worker of its text
    TEST_ASSERT_TRUE_MESSAGE(took(key, &undo), s_why);
    saved_as(key, "ring.txt", s_pasted, size);
    TEST_ASSERT_TRUE_MESSAGE(took(key, &redo), s_why);
    saved_as(key, "ring.txt", s_wanted, wanted_with(size, from, to, "z"));
    TEST_ASSERT_TRUE_MESSAGE(took(key, &undo), s_why);
    saved_as(key, "ring.txt", s_pasted, size);
    // a second delete, with a save at once, which must not take the file from under the worker
    span_selected(key, (Position){10ULL, 3ULL}, (Position){699990ULL, 2ULL});
    typed_with_worker(key, "y", 1ULL);
    saved_as(key, "ring.txt", s_wanted, wanted_with(size, from, to, "y"));
    TEST_ASSERT_TRUE_MESSAGE(took(key, &undo), s_why);
    saved_as(key, "ring.txt", s_pasted, size);
}

// the save of the view under `key` begun on its worker, as the window begins it
static void save_goes_on(const char *key)
{
    VerbaLinea err_msg = {s_why, EMBED_SIZEOF(s_why), 0ULL};
    TEST_ASSERT_EQUAL_INT(VIEW_SAVE_GOES_ON, view_save_begin(&(ViewSaveCfg){.key = key, .err_msg = &err_msg}));
}

void test_an_undo_to_the_save_before_is_a_change_while_a_save_goes_on(void)
{
    char key[NAME_MAX_LEN];
    char full[PATH_MAX_LEN];
    unsigned long long read = 0ULL;
    VerbaLinea err_msg = {s_why, EMBED_SIZEOF(s_why), 0ULL};
    const unsigned long long size = long_opened("again.txt", 700000u, key);
    const ViewCfg view = {.key = key};
    const ViewSaveCfg save = {.key = key, .err_msg = &err_msg};
    const ViewInput all = {.type = EDITOR_VIEW_KEY, .name = "select-all"};
    const ViewInput undo = {.type = EDITOR_VIEW_KEY, .name = "undo"};
    TEST_ASSERT_EQUAL_INT(0, view_modified(&view));
    TEST_ASSERT_TRUE(took(key, &all));
    typed_with_worker(key, "z", 1ULL);
    save_goes_on(key);
    TEST_ASSERT_EQUAL_INT(1, view_modified(&view));
    TEST_ASSERT_TRUE_MESSAGE(took(key, &undo), s_why);
    // the save that goes on writes the short text, and the long one is a change that the next save must write
    TEST_ASSERT_EQUAL_INT(1, view_modified(&view));
    save_goes_on(key);
    ViewSaveState state = VIEW_SAVE_GOES_ON;
    for (unsigned int turn = 0u; (state == VIEW_SAVE_GOES_ON) && (turn < 20000u); turn += 1u)
    {
        EMBED_CALL(query_milliseconds_internal.pause, QueryMillisecondsCtx, .milliseconds = 1u);
        state = view_save_state(&save);
    }
    TEST_ASSERT_EQUAL_INT(VIEW_SAVE_DONE, state);
    TEST_ASSERT_EQUAL_INT(0, view_modified(&view));
    EMBED_CALL(root_internal.full, JupyterRootCtx, .root = s_folder, .relative = "again.txt", .joined = full);
    TEST_ASSERT_TRUE(platform_file_read(full, (unsigned char *)s_saved, TEXT_MAX, &read));
    TEST_ASSERT_EQUAL_UINT64(size, read);
    TEST_ASSERT_TRUE(memor.cmp(&(MemoriaCfg){.src = s_saved, .other = s_pasted, .bytes = size}) == 0);
}

void test_edits_after_a_long_delete_undo_with_it_in_their_order(void)
{
    char key[NAME_MAX_LEN];
    const unsigned long long size = long_opened("order.txt", 700000u, key);
    const ViewInput undo = {.type = EDITOR_VIEW_KEY, .name = "undo"};
    const ViewInput start = {.type = VIEW_POSITION, .row = 0ULL, .column = 0ULL};
    const unsigned long long from = line_byte(10ULL);
    const unsigned long long to = line_byte(600000ULL);
    span_selected(key, (Position){10ULL, 0ULL}, (Position){600000ULL, 0ULL});
    typed_with_worker(key, "first\n", 6ULL);
    // a second long text goes out while the first is on its way
    const unsigned long long rest = line_byte(699000ULL);
    span_selected(key, (Position){11ULL, 0ULL}, (Position){99011ULL, 0ULL});
    typed_with_worker(key, "second\n", 7ULL);
    TEST_ASSERT_TRUE(took(key, &start));
    TEST_ASSERT_TRUE_MESSAGE(typed(key, "top\n", 4ULL), s_why);
    TEST_ASSERT_TRUE_MESSAGE(took(key, &undo), s_why);
    saved_as(key, "order.txt", s_wanted, wanted_with(size, from, rest, "first\nsecond\n"));
    TEST_ASSERT_TRUE_MESSAGE(took(key, &undo), s_why);
    saved_as(key, "order.txt", s_wanted, wanted_with(size, from, to, "first\n"));
    TEST_ASSERT_TRUE_MESSAGE(took(key, &undo), s_why);
    saved_as(key, "order.txt", s_pasted, size);
}

// The wait for the file `name`, until a write gets it. A thread that reads the file of a text can end just after the
// close. Windows gives no write to a file that a reader has open
static void let_go(const char *name)
{
    char full[PATH_MAX_LEN];
    EMBED_CALL(root_internal.full, JupyterRootCtx, .root = s_folder, .relative = name, .joined = full);
    int wrote = 0;
    for (unsigned int turn = 0u; !wrote && (turn < 5000u); turn += 1u)
    {
        wrote = EMBED_CALL(query_path_bytes_size_internal.file_write, QueryPathBytesSizeCtx, .path = full,
                           .bytes = "\n", .size = 1ULL);
        EMBED_CALL(query_milliseconds_internal.pause, QueryMillisecondsCtx, .milliseconds = wrote ? 0u : 1u);
    }
    TEST_ASSERT_TRUE_MESSAGE(wrote, name);
}

void test_the_step_gives_a_long_delete_its_place_and_a_close_lets_its_worker_go(void)
{
    char key[NAME_MAX_LEN];
    VerbaLinea err_msg = {s_why, EMBED_SIZEOF(s_why), 0ULL};
    const unsigned long long size = long_opened("step.txt", 700000u, key);
    const ViewInput all = {.type = EDITOR_VIEW_KEY, .name = "select-all"};
    const ViewInput undo = {.type = EDITOR_VIEW_KEY, .name = "undo"};
    TEST_ASSERT_TRUE(took(key, &all));
    typed_with_worker(key, "z", 1ULL);
    unsigned int turn = 0u;
    while (view_taken_step(&err_msg) && (turn < 20000u))
    {
        EMBED_CALL(query_milliseconds_internal.pause, QueryMillisecondsCtx, .milliseconds = 1u);
        turn += 1u;
    }
    TEST_ASSERT_TRUE(turn < 20000u);
    TEST_ASSERT_EQUAL_UINT64(0ULL, err_msg.at);
    TEST_ASSERT_TRUE_MESSAGE(took(key, &undo), s_why);
    saved_as(key, "step.txt", s_pasted, size);
    // the text closes under a worker that reads it, and its file opens anew
    TEST_ASSERT_TRUE(took(key, &all));
    typed_with_worker(key, "z", 1ULL);
    view_file_close(&(ViewAtCfg){.at = 0u});
    TEST_ASSERT_EQUAL_INT(0, pages_taken_reads(EMBED_NULL));
    let_go("step.txt");
    opened("step.txt", "one\n", key);
    TEST_ASSERT_EQUAL_INT(0, view_taken_step(&err_msg));
    saved_as(key, "step.txt", "one\n", 4ULL);
}

// the text that a long copy put on the clipboard of this suite, its bytes and how many came
static char s_copied[TEXT_MAX];
static unsigned long long s_copied_size;
static embed_atomic_u32 s_copies;
static int s_copy_refused;

static int copy_put(const SizeTextCtx *text)
{
    if (s_copy_refused)
    {
        return 0;
    }
    memor.cpy(&(MemoriaCfg){.dst = s_copied, .src = text->text, .bytes = text->size});
    s_copied_size = text->size;
    (void)EMBED_ATOMIC_ADD_32(&s_copies, 1u);
    return 1;
}

// the copy of a span of the view under `key` begun on a worker
static void copy_begun(const char *key, const Position from, const Position to)
{
    TEST_ASSERT_TRUE(pages_copied_begin(&(PagesTakenCfg){.key = key, .from = from, .to = to}, copy_put));
}

void test_a_long_copy_has_the_text_of_its_time_while_edits_and_a_save_go_on(void)
{
    char key[NAME_MAX_LEN];
    VerbaLinea err_msg = {s_why, EMBED_SIZEOF(s_why), 0ULL};
    const unsigned long long size = long_opened("copied.txt", 700000u, key);
    const unsigned long long from = line_byte(10ULL) + 3ULL;
    const unsigned long long to = line_byte(699990ULL) + 2ULL;
    EMBED_ATOMIC_STORE(&s_copies, 0u);
    s_copy_refused = 0;
    copy_begun(key, (Position){10ULL, 3ULL}, (Position){699990ULL, 2ULL});
    span_selected(key, (Position){5ULL, 0ULL}, (Position){699995ULL, 0ULL});
    TEST_ASSERT_TRUE_MESSAGE(typed(key, "z", 1ULL), s_why);
    // the save puts a new file in the place of the one that the worker reads, and thus waits for it
    saved_as(key, "copied.txt", s_wanted, wanted_with(size, line_byte(5ULL), line_byte(699995ULL), "z"));
    pages_copied_waited();
    TEST_ASSERT_EQUAL_UINT(1u, EMBED_ATOMIC_LOAD(&s_copies));
#if !defined(_WIN32)
    TEST_ASSERT_EQUAL_UINT64(to - from, s_copied_size);
    TEST_ASSERT_TRUE(memor.cmp(&(MemoriaCfg){.src = s_copied, .other = s_pasted + from, .bytes = to - from}) == 0);
#endif
    // the step has no notice of a copy that went to the clipboard
    while (view_taken_step(&err_msg))
    {
        EMBED_CALL(query_milliseconds_internal.pause, QueryMillisecondsCtx, .milliseconds = 1u);
    }
    TEST_ASSERT_EQUAL_UINT64(0ULL, err_msg.at);
}

void test_a_newer_copy_stops_a_long_one_and_a_close_lets_it_end(void)
{
    char key[NAME_MAX_LEN];
    VerbaLinea err_msg = {s_why, EMBED_SIZEOF(s_why), 0ULL};
    (void)long_opened("newer.txt", 700000u, key);
    EMBED_ATOMIC_STORE(&s_copies, 0u);
    s_copy_refused = 0;
    // a short span is no work for a worker
    TEST_ASSERT_FALSE(
        pages_copied_begin(&(PagesTakenCfg){.key = key, .from = {0ULL, 0ULL}, .to = {9ULL, 0ULL}}, copy_put));
    copy_begun(key, (Position){0ULL, 0ULL}, (Position){699999ULL, 0ULL});
    copy_begun(key, (Position){0ULL, 0ULL}, (Position){300000ULL, 0ULL});
    view_file_close(&(ViewAtCfg){.at = 0u});
    pages_copied_waited();
    // the clipboard has the last copy, and the close waited for its end
    TEST_ASSERT_TRUE(EMBED_ATOMIC_LOAD(&s_copies) >= 1u);
#if !defined(_WIN32)
    TEST_ASSERT_EQUAL_UINT64(line_byte(300000ULL), s_copied_size);
#endif
    TEST_ASSERT_EQUAL_INT(0, view_taken_step(&err_msg));
    TEST_ASSERT_EQUAL_UINT64(0ULL, err_msg.at);
    // a clipboard that takes no text gives a notice
    (void)long_opened("newer.txt", 700000u, key);
    s_copy_refused = 1;
    copy_begun(key, (Position){0ULL, 0ULL}, (Position){699999ULL, 0ULL});
    while (view_taken_step(&err_msg))
    {
        EMBED_CALL(query_milliseconds_internal.pause, QueryMillisecondsCtx, .milliseconds = 1u);
    }
    s_copy_refused = 0;
    TEST_ASSERT_NOT_EQUAL(0ULL, mmgr_line_finish(&err_msg));
    TEST_ASSERT_EQUAL_STRING(command_line_message("view-write.text-not-copied"), s_why);
}

// the key `name` pressed in the view `key`
static void pressed(const char *key, const char *name)
{
    const ViewInput input = {.type = EDITOR_VIEW_KEY, .name = name};
    TEST_ASSERT_TRUE_MESSAGE(took(key, &input), s_why);
}

// the view under `key` as its record is now
static CliView *view_now(const char *key)
{
    static CliView s_copy;
    CliView *const view = EMBED_CALL(view_get, ViewCtx, .key = key, .copy = &s_copy);
    TEST_ASSERT_NOT_NULL(view);
    return view;
}

// the steps of the program until no worker searches, with a frame after each. The return is 1 where a step wrote
static int searches_ended(const char *key)
{
    int wrote = 0;
    int goes_on = 1;
    for (unsigned int turn = 0u; goes_on && (turn < 20000u); turn += 1u)
    {
        VerbaLinea err_msg = {s_why, EMBED_SIZEOF(s_why), 0ULL};
        int edited = 0;
        goes_on = view_sought_step(&err_msg, &edited);
        TEST_ASSERT_EQUAL_UINT64_MESSAGE(0ULL, mmgr_line_finish(&err_msg), s_why);
        wrote = wrote || edited;
        (void)view_frame_build(&(ViewAtCfg){.key = key});
        EMBED_CALL(query_milliseconds_internal.pause, QueryMillisecondsCtx, .milliseconds = goes_on ? 1u : 0u);
    }
    TEST_ASSERT_FALSE(goes_on);
    TEST_ASSERT_FALSE(view_now(key)->find_seeks);
    return wrote;
}

// find opened in the view with `text` as its query, whose search a worker must take
static void sought(const char *key, const char *text, unsigned long long length)
{
    pressed(key, "find");
    TEST_ASSERT_TRUE_MESSAGE(typed(key, text, length), s_why);
    (void)view_frame_build(&(ViewAtCfg){.key = key});
    TEST_ASSERT_TRUE(view_now(key)->find_seeks);
}

// the match `at` of the view
static void match_is(const char *key, unsigned long long at, unsigned long long line, unsigned long long from,
                     unsigned long long to)
{
    unsigned long long match[3] = {0ULL, 0ULL, 0ULL};
    (void)g_platform_guard->movable_buf_read(&(CarcerMovableCfg){
        .cell = view_now(key)->match, .offset = at * EMBED_SIZEOF(match), .dst = match, .bytes = EMBED_SIZEOF(match)});
    TEST_ASSERT_EQUAL_UINT64(line, match[0]);
    TEST_ASSERT_EQUAL_UINT64(from, match[1]);
    TEST_ASSERT_EQUAL_UINT64(to, match[2]);
}

void test_a_worker_finds_each_match_of_a_long_text(void)
{
    char key[NAME_MAX_LEN];
    (void)long_opened("sought.txt", 700000u, key);
    // the lines 99, 1099 and so on have the text, 700 of them
    sought(key, "099 of", 6ULL);
    TEST_ASSERT_FALSE(searches_ended(key));
    TEST_ASSERT_EQUAL_UINT64(700ULL, view_now(key)->matches);
    for (unsigned long long at = 0ULL; at < 700ULL; at += 1ULL)
    {
        match_is(key, at, (at * 1000ULL) + 99ULL, 9ULL, 15ULL);
    }
    TEST_ASSERT_EQUAL_INT64(0LL, view_now(key)->current);
    // a next letter stops the search before it, and the matches are the ones of the whole query
    TEST_ASSERT_TRUE(typed(key, " ", 1ULL));
    (void)view_frame_build(&(ViewAtCfg){.key = key});
    TEST_ASSERT_TRUE(typed(key, "nowhere", 7ULL));
    (void)view_frame_build(&(ViewAtCfg){.key = key});
    TEST_ASSERT_FALSE(searches_ended(key));
    TEST_ASSERT_EQUAL_UINT64(0ULL, view_now(key)->matches);
    TEST_ASSERT_EQUAL_INT64(-1LL, view_now(key)->current);
}

void test_a_step_waits_for_its_match_and_a_cursor_that_moves_drops_it(void)
{
    char key[NAME_MAX_LEN];
    (void)long_opened("next.txt", 700000u, key);
    span_selected(key, (Position){650000ULL, 0ULL}, (Position){650000ULL, 0ULL});
    sought(key, "099 of", 6ULL);
    // three steps on, and one back, at once
    pressed(key, "next-match");
    pressed(key, "next-match");
    pressed(key, "next-match");
    pressed(key, "previous-match");
    TEST_ASSERT_FALSE(searches_ended(key));
    TEST_ASSERT_EQUAL_UINT64(651099ULL, view_now(key)->cursor.line);
    TEST_ASSERT_EQUAL_UINT64(15ULL, view_now(key)->cursor.col);
    TEST_ASSERT_EQUAL_INT64(651LL, view_now(key)->current);
    // from the start a step back goes round to the last match, which the end of the search tells
    pressed(key, "Escape");
    span_selected(key, (Position){0ULL, 0ULL}, (Position){0ULL, 0ULL});
    TEST_ASSERT_TRUE(typed(key, "x", 1ULL));
    pressed(key, "undo");
    pressed(key, "previous-match");
    TEST_ASSERT_EQUAL_INT(VIEW_FIND_WAITS_STEP, view_now(key)->find_waits);
    TEST_ASSERT_FALSE(searches_ended(key));
    TEST_ASSERT_EQUAL_UINT64(699099ULL, view_now(key)->cursor.line);
    // a cursor that moved since the key stays where it went
    pressed(key, "find");
    TEST_ASSERT_TRUE(typed(key, " ", 1ULL));
    pressed(key, "next-match");
    span_selected(key, (Position){7ULL, 0ULL}, (Position){7ULL, 0ULL});
    TEST_ASSERT_FALSE(searches_ended(key));
    TEST_ASSERT_EQUAL_UINT64(7ULL, view_now(key)->cursor.line);
}

void test_a_replace_of_all_waits_for_the_whole_search_of_the_text_as_it_is(void)
{
    char key[NAME_MAX_LEN];
    const unsigned long long size = long_opened("all.txt", 700000u, key);
    pressed(key, "replace");
    sought(key, "0099 of", 7ULL);
    pressed(key, "replace-all");
    TEST_ASSERT_EQUAL_INT(VIEW_FIND_WAITS_REPLACE_ALL, view_now(key)->find_waits);
    // Escape lets the command go, and the text stays as it is
    pressed(key, "Escape");
    span_selected(key, (Position){0ULL, 0ULL}, (Position){1ULL, 0ULL});
    TEST_ASSERT_TRUE(typed(key, "z", 1ULL));
    saved_as(key, "all.txt", s_wanted, wanted_with(size, 0ULL, line_byte(1ULL), "z"));
    TEST_ASSERT_FALSE(searches_ended(key));
    // the whole search ends, and the step then replaces each match with the empty text of the field.
    // Find kept its query, and the space goes after it
    sought(key, " ", 1ULL);
    pressed(key, "replace-all");
    TEST_ASSERT_EQUAL_INT(VIEW_FIND_WAITS_REPLACE_ALL, view_now(key)->find_waits);
    TEST_ASSERT_TRUE(searches_ended(key));
    TEST_ASSERT_EQUAL_UINT64(0ULL, view_now(key)->matches);
    VerbaLinea wanted = {s_wanted, TEXT_MAX, 0ULL};
    mmgr_line_put(&wanted, "z");
    for (unsigned long long at = line_byte(1ULL), line = 1ULL; at < size; line += 1ULL)
    {
        const unsigned long long next = (line == 699999ULL) ? size : at + (line_byte(2ULL) - line_byte(1ULL));
        const int gone = (line % 10000ULL) == 99ULL;
        mmgr_line_put_n(&wanted, s_pasted + at, gone ? 8ULL : next - at);
        mmgr_line_put_n(&wanted, s_pasted + at + 16ULL, gone ? next - at - 16ULL : 0ULL);
        at = next;
    }
    saved_as(key, "all.txt", s_wanted, mmgr_line_finish(&wanted));
}

void test_a_save_and_a_close_stop_a_search(void)
{
    char key[NAME_MAX_LEN];
    const unsigned long long size = long_opened("stop.txt", 700000u, key);
    TEST_ASSERT_TRUE(typed(key, "z", 1ULL));
    sought(key, "099 of", 6ULL);
    saved_as(key, "stop.txt", s_wanted, wanted_with(size, 0ULL, 0ULL, "z"));
    // the search that the save stopped begins again
    TEST_ASSERT_FALSE(searches_ended(key));
    TEST_ASSERT_EQUAL_UINT64(700ULL, view_now(key)->matches);
    TEST_ASSERT_TRUE(typed(key, " ", 1ULL));
    (void)view_frame_build(&(ViewAtCfg){.key = key});
    TEST_ASSERT_TRUE(view_now(key)->find_seeks);
    view_file_close(&(ViewAtCfg){.at = 0u});
    char left[NAME_MAX_LEN];
    for (unsigned int at = 0u; at < PAGES_TAKEN_PLACES; at += 1u)
    {
        TEST_ASSERT_FALSE(pages_sought_key(at, left));
    }
}

// the steps of the program until no change of lines goes on, with the notice of the last at s_why. The return is the
// bytes of the notice
static unsigned long long change_ended_step(void)
{
    VerbaLinea err_msg = {s_why, EMBED_SIZEOF(s_why), 0ULL};
    unsigned int turn = 0u;
    while (view_paste_step(&err_msg) && (turn < 20000u))
    {
        EMBED_CALL(query_milliseconds_internal.pause, QueryMillisecondsCtx, .milliseconds = 1u);
        turn += 1u;
    }
    TEST_ASSERT_EQUAL_INT(VIEW_PASTE_NONE, view_paste_state());
    return mmgr_line_finish(&err_msg);
}

// the command `name` pressed, whose change a worker must take
static void change_begun(const char *key, const char *name)
{
    pressed(key, name);
    TEST_ASSERT_TRUE(view_paste_changes());
    TEST_ASSERT_NOT_EQUAL(0ULL, view_paste_going());
}

// the text at s_pasted with the lines from `first` to `last` changed, into s_wanted. Each such line has `before` at its
// start, and its small characters are capitals where `upper`
static unsigned long long wanted_lines(unsigned long long size, unsigned long long first, unsigned long long last,
                                       const char *before, int upper)
{
    VerbaLinea wanted = {s_wanted, TEXT_MAX, 0ULL};
    unsigned long long line = 0ULL;
    int starts = 1;
    for (unsigned long long at = 0ULL; at < size; at += 1ULL)
    {
        const int inside = (line >= first) && (line <= last);
        mmgr_line_put(&wanted, (starts && inside) ? before : "");
        // Explicit cast reads the char as its byte. The characters outside ASCII are e with an acute, whose second byte
        // moves with its case, and two with no case
        const unsigned char byte = (unsigned char)s_pasted[at];
        const int acute = (byte == 0xa9u) && (at != 0ULL) && ((unsigned char)s_pasted[at - 1ULL] == 0xc3u);
        const int small = ((byte >= 'a') && (byte <= 'z')) || acute;
        mmgr_line_ch(&wanted, (char)((inside && upper && small) ? byte - 0x20u : byte));
        starts = byte == '\n';
        line += starts ? 1ULL : 0ULL;
    }
    return mmgr_line_finish(&wanted);
}

void test_a_change_of_many_lines_goes_on_a_worker_and_is_one_step_of_undo(void)
{
    char key[NAME_MAX_LEN];
    view_paste_later(1);
    const unsigned long long size = long_opened("lines.txt", 700000u, key);
    const Position from = {3ULL, 0ULL};
    const Position to = {699990ULL, 4ULL};
    // the lines go a step deeper, and the text typed before them goes on
    span_selected(key, from, to);
    change_begun(key, "indent-line");
    TEST_ASSERT_EQUAL_UINT64_MESSAGE(0ULL, change_ended_step(), s_why);
    CliView *view = view_now(key);
    TEST_ASSERT_EQUAL_UINT64(3ULL, view->anchor.line);
    TEST_ASSERT_EQUAL_UINT64(0ULL, view->anchor.col);
    TEST_ASSERT_EQUAL_UINT64(699990ULL, view->cursor.line);
    TEST_ASSERT_EQUAL_UINT64(8ULL, view->cursor.col);
    saved_as(key, "lines.txt", s_wanted, wanted_lines(size, 3ULL, 699990ULL, "    ", 0));
    // back out again by the command, and then by undo and redo
    change_begun(key, "outdent-line");
    TEST_ASSERT_EQUAL_UINT64_MESSAGE(0ULL, change_ended_step(), s_why);
    TEST_ASSERT_EQUAL_UINT64(4ULL, view_now(key)->cursor.col);
    saved_as(key, "lines.txt", s_pasted, size);
    pressed(key, "undo");
    saved_as(key, "lines.txt", s_wanted, wanted_lines(size, 3ULL, 699990ULL, "    ", 0));
    pressed(key, "undo");
    saved_as(key, "lines.txt", s_pasted, size);
    pressed(key, "redo");
    saved_as(key, "lines.txt", s_wanted, wanted_lines(size, 3ULL, 699990ULL, "    ", 0));
    pressed(key, "undo");
    // a change that leaves each line as it is makes no step and no notice
    span_selected(key, from, to);
    const unsigned int done = view_now(key)->undo.done;
    change_begun(key, "outdent-line");
    TEST_ASSERT_EQUAL_UINT64_MESSAGE(0ULL, change_ended_step(), s_why);
    TEST_ASSERT_EQUAL_UINT(done, view_now(key)->undo.done);
    view_paste_later(0);
}

void test_a_change_of_case_keeps_a_selection_in_either_direction(void)
{
    char key[NAME_MAX_LEN];
    view_paste_later(1);
    const unsigned long long size = long_opened("case.txt", 700000u, key);
    // the cursor is at the start of the selection
    span_selected(key, (Position){699999ULL, 45ULL - 7ULL}, (Position){0ULL, 0ULL});
    change_begun(key, "upper-case");
    TEST_ASSERT_EQUAL_UINT64_MESSAGE(0ULL, change_ended_step(), s_why);
    TEST_ASSERT_EQUAL_UINT64(0ULL, view_now(key)->cursor.line);
    TEST_ASSERT_EQUAL_UINT64(699999ULL, view_now(key)->anchor.line);
    TEST_ASSERT_EQUAL_UINT64(38ULL, view_now(key)->anchor.col);
    saved_as(key, "case.txt", s_wanted, wanted_lines(size, 0ULL, 699999ULL, "", 1));
    change_begun(key, "lower-case");
    TEST_ASSERT_EQUAL_UINT64_MESSAGE(0ULL, change_ended_step(), s_why);
    saved_as(key, "case.txt", s_pasted, size);
    // a short selection takes no worker, and stays too
    span_selected(key, (Position){0ULL, 4ULL}, (Position){0ULL, 0ULL});
    pressed(key, "upper-case");
    TEST_ASSERT_EQUAL_INT(VIEW_PASTE_NONE, view_paste_state());
    TEST_ASSERT_EQUAL_UINT64(0ULL, view_now(key)->cursor.col);
    TEST_ASSERT_EQUAL_UINT64(4ULL, view_now(key)->anchor.col);
    view_paste_later(0);
}

void test_an_edit_outside_the_changed_lines_goes_on_and_one_inside_drops_the_change(void)
{
    char key[NAME_MAX_LEN];
    view_paste_later(1);
    const unsigned long long size = long_opened("inside.txt", 700000u, key);
    span_selected(key, (Position){10ULL, 0ULL}, (Position){699990ULL, 1ULL});
    change_begun(key, "indent-line");
    // a second change waits for the first, with its reason
    TEST_ASSERT_FALSE(took(key, &(ViewInput){.type = EDITOR_VIEW_KEY, .name = "upper-case"}));
    TEST_ASSERT_EQUAL_STRING(command_line_message("view-write.change-waits"), s_why);
    span_selected(key, (Position){2ULL, 0ULL}, (Position){2ULL, 0ULL});
    TEST_ASSERT_TRUE_MESSAGE(typed(key, "z\nz", 3ULL), s_why);
    TEST_ASSERT_EQUAL_UINT64_MESSAGE(0ULL, change_ended_step(), s_why);
    TEST_ASSERT_EQUAL_UINT64(3ULL, view_now(key)->cursor.line);
    TEST_ASSERT_EQUAL_UINT64(1ULL, view_now(key)->cursor.col);
    // the change is on the lines that it had, one further down now
    unsigned long long wanted = wanted_lines(size, 10ULL, 699990ULL, "    ", 0);
    const unsigned long long place = line_byte(2ULL);
    memor.move_up(&(MemoriaCfg){.dst = s_wanted + place + 3ULL, .src = s_wanted + place, .bytes = wanted - place});
    memor.cpy(&(MemoriaCfg){.dst = s_wanted + place, .src = "z\nz", .bytes = 3ULL});
    wanted += 3ULL;
    saved_as(key, "inside.txt", s_wanted, wanted);
    pressed(key, "undo");
    pressed(key, "undo");
    saved_as(key, "inside.txt", s_pasted, size);
    // an edit in the lines drops the change, and stays
    span_selected(key, (Position){10ULL, 0ULL}, (Position){699990ULL, 1ULL});
    change_begun(key, "indent-line");
    span_selected(key, (Position){500ULL, 0ULL}, (Position){500ULL, 0ULL});
    TEST_ASSERT_TRUE_MESSAGE(typed(key, "z", 1ULL), s_why);
    TEST_ASSERT_NOT_EQUAL(0ULL, change_ended_step());
    TEST_ASSERT_EQUAL_STRING(command_line_message("view-write.change-dropped"), s_why);
    saved_as(key, "inside.txt", s_wanted, wanted_with(size, line_byte(500ULL), line_byte(500ULL), "z"));
    // undo takes the change that goes on back, and no step before it. A step made since goes first
    span_selected(key, (Position){10ULL, 0ULL}, (Position){699990ULL, 1ULL});
    change_begun(key, "indent-line");
    pressed(key, "undo");
    TEST_ASSERT_EQUAL_UINT64_MESSAGE(0ULL, change_ended_step(), s_why);
    saved_as(key, "inside.txt", s_wanted, wanted_with(size, line_byte(500ULL), line_byte(500ULL), "z"));
    // text typed just before the change and just after its begin is two steps, inside the time of a join too
    span_selected(key, (Position){0ULL, 0ULL}, (Position){0ULL, 0ULL});
    TEST_ASSERT_TRUE_MESSAGE(typed(key, "p", 1ULL), s_why);
    const unsigned int steps = view_now(key)->undo.done;
    span_selected(key, (Position){10ULL, 0ULL}, (Position){699990ULL, 1ULL});
    change_begun(key, "indent-line");
    span_selected(key, (Position){0ULL, 1ULL}, (Position){0ULL, 1ULL});
    TEST_ASSERT_TRUE_MESSAGE(typed(key, "q", 1ULL), s_why);
    TEST_ASSERT_EQUAL_UINT(steps + 1u, view_now(key)->undo.done);
    pressed(key, "undo");
    TEST_ASSERT_TRUE(view_paste_waits(key));
    pressed(key, "undo");
    TEST_ASSERT_FALSE(view_paste_waits(key));
    TEST_ASSERT_EQUAL_UINT(steps, view_now(key)->undo.done);
    TEST_ASSERT_EQUAL_UINT64_MESSAGE(0ULL, change_ended_step(), s_why);
    pressed(key, "undo");
    saved_as(key, "inside.txt", s_wanted, wanted_with(size, line_byte(500ULL), line_byte(500ULL), "z"));
    // Escape stops a change with no notice, and a close lets one go
    span_selected(key, (Position){10ULL, 0ULL}, (Position){699990ULL, 1ULL});
    change_begun(key, "indent-line");
    pressed(key, "Escape");
    TEST_ASSERT_EQUAL_UINT64_MESSAGE(0ULL, change_ended_step(), s_why);
    saved_as(key, "inside.txt", s_wanted, wanted_with(size, line_byte(500ULL), line_byte(500ULL), "z"));
    change_begun(key, "indent-line");
    view_file_close(&(ViewAtCfg){.at = 0u});
    TEST_ASSERT_EQUAL_INT(0, pages_taken_reads(EMBED_NULL));
    TEST_ASSERT_EQUAL_UINT64_MESSAGE(0ULL, change_ended_step(), s_why);
    view_paste_later(0);
}

void test_a_comment_on_many_lines_goes_in_and_out_on_a_worker(void)
{
    char key[NAME_MAX_LEN];
    view_paste_later(1);
    const unsigned long long size = long_opened("marks.c", 700000u, key);
    TEST_ASSERT_EQUAL_STRING("//", view_now(key)->comment_line);
    span_selected(key, (Position){1ULL, 0ULL}, (Position){699998ULL, 5ULL});
    change_begun(key, "comment");
    TEST_ASSERT_EQUAL_UINT64_MESSAGE(0ULL, change_ended_step(), s_why);
    saved_as(key, "marks.c", s_wanted, wanted_lines(size, 1ULL, 699998ULL, "// ", 0));
    change_begun(key, "comment");
    TEST_ASSERT_EQUAL_UINT64_MESSAGE(0ULL, change_ended_step(), s_why);
    saved_as(key, "marks.c", s_pasted, size);
    view_paste_later(0);
}

// Lines in no order at s_pasted, of 3 to 11 bytes, with numbers, both cases, empty lines and many repeats. One line in
// the middle has 700000 bytes, past the window of a merge. The return is their bytes
static unsigned long long mixed_lines(unsigned int lines)
{
    static const char *const word[8] = {"b", "B", "a", "A", "", "_", "\xc3\xa9", "z z"};
    VerbaLinea line = {s_pasted, TEXT_MAX, 0ULL};
    unsigned int random = 12345u;
    for (unsigned int at = 0u; at < lines; at += 1u)
    {
        random = (random * 1103515245u) + 12345u;
        mmgr_line_put(&line, (at != 0u) ? "\n" : "");
        if (((random >> 8u) % 50u) != 0u)
        {
            mmgr_line_put(&line, word[(random >> 16u) & 7u]);
            mmgr_line_decimal(&line, (random >> 10u) % 400000u, 1u);
            mmgr_line_put(&line, word[(random >> 20u) & 7u]);
        }
        for (unsigned int more = 0u; (at == (lines / 2u)) && (more < 700000u); more += 1u)
        {
            mmgr_line_ch(&line, 'm');
        }
    }
    return mmgr_line_finish(&line);
}

// `command` on all of the text at s_pasted, on the thread of the view and then on workers. The two give the same
// bytes, and one undo gives the text back
static void ordered_as_short(const char *command, unsigned long long size)
{
    char key[NAME_MAX_LEN];
    char full[PATH_MAX_LEN];
    s_pasted[size] = 0;
    view_paste_later(0);
    opened("order.txt", s_pasted, key);
    index_ended(key);
    pressed(key, "select-all");
    pressed(key, command);
    TEST_ASSERT_EQUAL_INT(VIEW_PASTE_NONE, view_paste_state());
    const Position cursor = view_now(key)->cursor;
    const Position anchor = view_now(key)->anchor;
    VerbaLinea err_msg = {s_why, EMBED_SIZEOF(s_why), 0ULL};
    EMBED_CALL(root_internal.full, JupyterRootCtx, .root = s_folder, .relative = "order.txt", .joined = full);
    TEST_ASSERT_TRUE(EMBED_CALL(view_save_table.save, ViewSaveCfg, .key = key, .full = full, .err_msg = &err_msg));
    unsigned long long wanted = 0ULL;
    TEST_ASSERT_TRUE(platform_file_read(full, (unsigned char *)s_wanted, TEXT_MAX, &wanted));
    pressed(key, "undo");
    saved_as(key, "order.txt", s_pasted, size);
    view_paste_later(1);
    pressed(key, "select-all");
    change_begun(key, command);
    TEST_ASSERT_EQUAL_UINT64_MESSAGE(0ULL, change_ended_step(), s_why);
    saved_as(key, "order.txt", s_wanted, wanted);
    TEST_ASSERT_EQUAL_UINT64(cursor.line, view_now(key)->cursor.line);
    TEST_ASSERT_EQUAL_UINT64(cursor.col, view_now(key)->cursor.col);
    TEST_ASSERT_EQUAL_UINT64(anchor.line, view_now(key)->anchor.line);
    TEST_ASSERT_EQUAL_UINT64(anchor.col, view_now(key)->anchor.col);
    // a second time the lines are in order, and that makes no step and no notice
    const unsigned int steps = view_now(key)->undo.done;
    change_begun(key, command);
    TEST_ASSERT_EQUAL_UINT64_MESSAGE(0ULL, change_ended_step(), s_why);
    TEST_ASSERT_EQUAL_UINT(steps, view_now(key)->undo.done);
    pressed(key, "undo");
    saved_as(key, "order.txt", s_pasted, size);
    view_file_close(&(ViewAtCfg){.at = 0u});
    view_paste_later(0);
}

void test_a_short_sort_keeps_the_empty_lines(void)
{
    char key[NAME_MAX_LEN];
    opened("empty.txt", "b\n\na\n\nb", key);
    pressed(key, "select-all");
    pressed(key, "sort-ascending");
    saved_as(key, "empty.txt", "\n\na\nb\nb", 7ULL);
    pressed(key, "select-all");
    pressed(key, "unique-lines");
    saved_as(key, "empty.txt", "\na\nb", 4ULL);
}

void test_lines_sorted_on_workers_are_as_a_short_sort_has_them(void)
{
    ordered_as_short("sort-ascending", mixed_lines(1500000u));
}

void test_lines_sorted_from_the_last_on_workers_keep_level_lines_in_their_order(void)
{
    ordered_as_short("sort-descending", mixed_lines(1500000u));
}

void test_repeated_lines_go_out_on_workers_as_a_short_change_takes_them(void)
{
    ordered_as_short("unique-lines", mixed_lines(1500000u));
}

void test_a_sort_of_more_parts_than_workers_goes_on_with_edits_and_a_close(void)
{
    char key[NAME_MAX_LEN];
    view_paste_later(1);
    const unsigned int lines = 1000000u;
    const unsigned long long size = long_opened("parts.txt", lines, key);
    TEST_ASSERT_GREATER_THAN(40ULL << 20u, size);
    // the first line stays out of the sort, and gets text while the workers have the rest
    span_selected(key, (Position){1ULL, 0ULL}, (Position){lines - 1ULL, 1ULL});
    change_begun(key, "sort-descending");
    span_selected(key, (Position){0ULL, 0ULL}, (Position){0ULL, 0ULL});
    TEST_ASSERT_TRUE_MESSAGE(typed(key, "z", 1ULL), s_why);
    TEST_ASSERT_EQUAL_UINT64_MESSAGE(0ULL, change_ended_step(), s_why);
    TEST_ASSERT_EQUAL_UINT64(0ULL, view_now(key)->cursor.line);
    // the lines from the last to the second, after the first
    const unsigned long long second = line_byte(1ULL);
    s_wanted[0] = 'z';
    memor.cpy(&(MemoriaCfg){.dst = s_wanted + 1, .src = s_pasted, .bytes = second});
    unsigned long long at = second + 1ULL;
    unsigned long long end = size;
    while (end > second)
    {
        unsigned long long start = end;
        while (s_pasted[start - 1ULL] != '\n')
        {
            start -= 1ULL;
        }
        memor.cpy(&(MemoriaCfg){.dst = s_wanted + at, .src = s_pasted + start, .bytes = end - start});
        at += end - start;
        s_wanted[at] = '\n';
        at += 1ULL;
        end = start - 1ULL;
    }
    saved_as(key, "parts.txt", s_wanted, size + 1ULL);
    pressed(key, "undo");
    pressed(key, "undo");
    saved_as(key, "parts.txt", s_pasted, size);
    // Escape and a close each stop the workers, and the next sort begins
    span_selected(key, (Position){1ULL, 0ULL}, (Position){lines - 1ULL, 1ULL});
    change_begun(key, "sort-descending");
    pressed(key, "Escape");
    TEST_ASSERT_EQUAL_UINT64_MESSAGE(0ULL, change_ended_step(), s_why);
    saved_as(key, "parts.txt", s_pasted, size);
    change_begun(key, "unique-lines");
    view_file_close(&(ViewAtCfg){.at = 0u});
    TEST_ASSERT_EQUAL_INT(0, pages_taken_reads(EMBED_NULL));
    TEST_ASSERT_EQUAL_UINT64_MESSAGE(0ULL, change_ended_step(), s_why);
    view_paste_later(0);
}

// `command` on the lines from `from` to `to`, which must give the `size` bytes at s_wanted, and then its undo, which
// must give the `was` bytes at s_pasted back
static void bytes_changed(const char *key, const char *command, const Position span[2], unsigned long long size,
                          unsigned long long was)
{
    span_selected(key, span[0], span[1]);
    pressed(key, command);
    TEST_ASSERT_EQUAL_UINT64_MESSAGE(0ULL, change_ended_step(), s_why);
    saved_as(key, "bytes.txt", s_wanted, size);
    pressed(key, "undo");
    saved_as(key, "bytes.txt", s_pasted, was);
}

// The commands of lines on a text with bytes that start no character. They are the first of three, one that continues
// none, the first of four, and a zero. The changes go on workers where `later`
static void bytes_kept(int later)
{
    static const char alone[7] = {(char)0xe9, 'x', (char)0x80, 'y', (char)0xf0, 'z', 0};
    char key[NAME_MAX_LEN];
    char full[PATH_MAX_LEN];
    const unsigned long long size = pasted_lines(60000u);
    TEST_ASSERT_GREATER_THAN(2ULL << 20u, size);
    // the bytes end the line 40000, and the last line
    const unsigned long long line = line_byte(40000ULL);
    const unsigned long long next = line_byte(40001ULL);
    memor.cpy(&(MemoriaCfg){.dst = s_pasted + next - 8ULL, .src = alone, .bytes = 7ULL});
    memor.cpy(&(MemoriaCfg){.dst = s_pasted + size - 7ULL, .src = alone, .bytes = 7ULL});
    // a file of the bytes, as the writer of the suites takes no zero
    cli_unity_file(s_folder, "bytes.txt", "");
    EMBED_CALL(root_internal.full, JupyterRootCtx, .root = s_folder, .relative = "bytes.txt", .joined = full);
    TEST_ASSERT_TRUE(platform_file_appended(full, s_pasted, size));
    VerbaLinea err_msg = {s_why, EMBED_SIZEOF(s_why), 0ULL};
    const int at = view_file_open(s_folder, "bytes.txt", 20u, 80u, EMBED_NULL, &err_msg);
    (void)mmgr_line_finish(&err_msg);
    TEST_ASSERT_TRUE_MESSAGE(at >= 0, s_why);
    TEST_ASSERT_TRUE(editor_view_key(&(ViewAtCfg){.at = (unsigned int)at, .key_out = key}));
    index_ended(key);
    view_paste_later(later);
    const Position all[2] = {{0ULL, 0ULL}, {59999ULL, 1000000ULL}};
    const Position one[2] = {{40000ULL, 0ULL}, {40000ULL, 1000000ULL}};
    bytes_changed(key, "indent-line", all, wanted_lines(size, 0ULL, 59999ULL, "    ", 0), size);
    bytes_changed(key, "indent-line", one, wanted_lines(size, 40000ULL, 40000ULL, "    ", 0), size);
    bytes_changed(key, "upper-case", all, wanted_lines(size, 0ULL, 59999ULL, "", 1), size);
    bytes_changed(key, "upper-case", one, wanted_lines(size, 40000ULL, 40000ULL, "", 1), size);
    // each line has its number, and thus the last comes first
    unsigned long long put = 0ULL;
    for (unsigned long long end = size + 1ULL; end != 0ULL;)
    {
        unsigned long long start = end - 1ULL;
        while ((start != 0ULL) && (s_pasted[start - 1ULL] != '\n'))
        {
            start -= 1ULL;
        }
        memor.cpy(&(MemoriaCfg){.dst = s_wanted + put, .src = s_pasted + start, .bytes = end - 1ULL - start});
        put += end - 1ULL - start;
        s_wanted[put] = '\n';
        put += 1ULL;
        end = start;
    }
    bytes_changed(key, "sort-descending", all, size, size);
    // the line of the bytes taken out, and then the whole text
    const unsigned long long rest = size - next;
    memor.cpy(&(MemoriaCfg){.dst = s_wanted, .src = s_pasted, .bytes = line});
    memor.cpy(&(MemoriaCfg){.dst = s_wanted + line, .src = s_pasted + next, .bytes = rest});
    const Position whole[2] = {{40000ULL, 0ULL}, {40001ULL, 0ULL}};
    bytes_changed(key, "Delete", whole, line + rest, size);
    bytes_changed(key, "Delete", all, 0ULL, size);
    // a copy of the line goes under it with each byte
    memor.cpy(&(MemoriaCfg){.dst = s_wanted, .src = s_pasted, .bytes = next});
    memor.cpy(&(MemoriaCfg){.dst = s_wanted + next, .src = s_pasted + line, .bytes = size - line});
    bytes_changed(key, "copy-line-down", one, size + (next - line), size);
    // the end of the line is after its last byte, each of them a column
    span_selected(key, one[1], one[1]);
    const unsigned long long column = view_now(key)->cursor.col;
    pressed(key, "Backspace");
    pressed(key, "undo");
    TEST_ASSERT_EQUAL_UINT64(column, view_now(key)->cursor.col);
    saved_as(key, "bytes.txt", s_pasted, size);
    view_file_close(&(ViewAtCfg){.at = 0u});
    view_paste_later(0);
}

void test_a_change_and_its_undo_keep_bytes_that_start_no_character(void)
{
    bytes_kept(0);
}

void test_a_change_on_a_worker_keeps_bytes_that_start_no_character(void)
{
    bytes_kept(1);
}

#if defined(__linux__)
// the permission bits `mode` of the shadow of the file `name`
static void shadow_mode(const char *name, unsigned int mode)
{
    char full[PATH_MAX_LEN];
    shadow_path(name, full);
    // -100 is AT_FDCWD, the folder of the process
    TEST_ASSERT_EQUAL_INT(0, (int)linux_call3(LINUX_CALL_FCHMODAT, -100L, (long)full, (long)mode));
}

void test_a_long_delete_that_the_shadow_refuses_comes_back_once_the_shadow_has_room(void)
{
    char key[NAME_MAX_LEN];
    VerbaLinea err_msg = {s_why, EMBED_SIZEOF(s_why), 0ULL};
    const unsigned long long size = long_opened("refused.txt", 800000u, key);
    const ViewInput all = {.type = EDITOR_VIEW_KEY, .name = "select-all"};
    const ViewInput undo = {.type = EDITOR_VIEW_KEY, .name = "undo"};
    TEST_ASSERT_TRUE(took(key, &all));
    typed_with_worker(key, "z", 1ULL);
    shadow_mode("refused.txt", 0400u);
    unsigned int turn = 0u;
    while (view_taken_step(&err_msg) && (turn < 20000u))
    {
        EMBED_CALL(query_milliseconds_internal.pause, QueryMillisecondsCtx, .milliseconds = 1u);
        turn += 1u;
    }
    TEST_ASSERT_TRUE(turn < 20000u);
    TEST_ASSERT_NOT_EQUAL(0ULL, mmgr_line_finish(&err_msg));
    TEST_ASSERT_EQUAL_STRING(command_line_message("view-write.text-taken-kept"), s_why);
    TEST_ASSERT_EQUAL_INT(1, pages_taken_unwritten());
    // the next step does not tell it again
    err_msg.at = 0ULL;
    TEST_ASSERT_EQUAL_INT(0, view_taken_step(&err_msg));
    TEST_ASSERT_EQUAL_UINT64(0ULL, err_msg.at);
    // the undo tries again, and its step stays where the shadow refuses once more
    TEST_ASSERT_FALSE(took(key, &undo));
    TEST_ASSERT_EQUAL_STRING(command_line_message("view-write.text-taken-kept"), s_why);
    TEST_ASSERT_EQUAL_INT(1, pages_taken_unwritten());
    shadow_mode("refused.txt", 0600u);
    TEST_ASSERT_TRUE_MESSAGE(took(key, &undo), s_why);
    TEST_ASSERT_EQUAL_INT(0, pages_taken_unwritten());
    saved_as(key, "refused.txt", s_pasted, size);
    // a shadow that takes no byte refuses the delete itself, and the text stays
    shadow_mode("refused.txt", 0400u);
    TEST_ASSERT_TRUE(took(key, &all));
    TEST_ASSERT_FALSE(typed(key, "z", 1ULL));
    TEST_ASSERT_EQUAL_STRING(command_line_message("view-write.text-taken-unwritten"), s_why);
    shadow_mode("refused.txt", 0600u);
    saved_as(key, "refused.txt", s_pasted, size);
    // a close lets a refused text go
    TEST_ASSERT_TRUE(took(key, &all));
    typed_with_worker(key, "z", 1ULL);
    shadow_mode("refused.txt", 0400u);
    while (view_taken_step(&err_msg))
    {
        EMBED_CALL(query_milliseconds_internal.pause, QueryMillisecondsCtx, .milliseconds = 1u);
    }
    TEST_ASSERT_EQUAL_INT(1, pages_taken_unwritten());
    view_close(&(ViewCfg){.key = key});
    TEST_ASSERT_EQUAL_INT(0, pages_taken_unwritten());
}
#else
void test_a_long_delete_that_the_shadow_refuses_comes_back_once_the_shadow_has_room(void)
{
    TEST_IGNORE_MESSAGE("the case sets the permission bits of a file with a call of Linux");
}
#endif

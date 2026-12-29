// tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
// SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
// test_history_long.c: the cases of one source, named below.
// Each function of the source gets a case that shows what it does. The source:
// ui/cli/src/editor/history_long.c
#include "base/callback_cfg/callback_cfg.h"
#include "ui/cli/src/editor/history_long.h"
#include "utils/test/src/ui/cli/unit/support/cli_unity.h"

// the saves of a case, and the most records that they leave
#define LONG_SAVES 40u
#define LONG_STAMPS (LONG_SAVES + 1u)

static char s_folder[PATH_MAX_LEN];
static char s_text[1u << 18u];
static char s_read[2][1u << 20u];
static FilePaged s_paged;
static FileSaving s_saving;
static int s_open;
static unsigned long long s_stamps[LONG_STAMPS + 1u];
static unsigned int s_count;
static embed_atomic_u32 s_stored;

void setUp(void)
{
    cli_unity_begun();
    cli_unity_folder("history_long", s_folder);
    s_count = 0u;
}

static void text_let_go(void)
{
    if (s_open)
    {
        EMBED_CALL(file_saving_close, FileSavingCfg, .saving = &s_saving);
        s_open = 0;
    }
}

void tearDown(void)
{
    text_let_go();
}

// the path of the file `name` of the case, or of its copy `at` where `name` is a stem of copies
static const char *path_of(const char *name, unsigned long long at)
{
    static char s_paths[4][PATH_MAX_LEN];
    static unsigned int s_next;
    char *const path = s_paths[s_next % 4u];
    s_next += 1u;
    VerbaLinea line = {path, PATH_MAX_LEN, 0ULL};
    mmgr_line_put(&line, s_folder);
    mmgr_line_ch(&line, '/');
    mmgr_line_put(&line, name);
    if (at != 0ULL)
    {
        mmgr_line_decimal(&line, at, 1u);
    }
    TEST_ASSERT_NOT_EQUAL_UINT64(0ULL, mmgr_line_finish(&line));
    return path;
}

// the file at `path` read into the buffer `side`: its size
static unsigned long long file_read(const char *path, unsigned int side)
{
    unsigned long long got = 0ULL;
    TEST_ASSERT_TRUE_MESSAGE(platform_file_read_at(path, 0ULL, s_read[side], EMBED_SIZEOF(s_read[side]), &got), path);
    return got;
}

static void files_same(const char *one, const char *other)
{
    const unsigned long long size = file_read(one, 0u);
    TEST_ASSERT_EQUAL_UINT64(size, file_read(other, 1u));
    TEST_ASSERT_TRUE((size == 0ULL) ||
                     (memor.cmp(&(MemoriaCfg){.src = s_read[0], .other = s_read[1], .bytes = (embed_word)size}) == 0));
}

static void file_copied(const char *from, const char *to)
{
    const unsigned long long size = file_read(from, 0u);
    TEST_ASSERT_TRUE(platform_file_written(to, s_read[0], size));
}

// the file of the case open as a text, with its index whole
static void text_opened(void)
{
    TEST_ASSERT_TRUE(EMBED_CALL(file_saving_opened, FileSavingOpenCfg, .saving = &s_saving, .paged = &s_paged,
                                .path = path_of("long.txt", 0ULL), .ending_before = ".~h.before",
                                .ending_next = ".h.new", .shared = 1));
    TEST_ASSERT_EQUAL_INT(FILE_PAGE_DONE, EMBED_CALL(file_paging_open, FilePagingOpenCfg, .paged = &s_paged,
                                                     .path = path_of("long.txt", 0ULL),
                                                     .shadow = path_of("shadow", 0ULL), .owner = g_editor_owner));
    s_open = 1;
    EMBED_CALL(file_paging_index_read, FilePagingCfg, .paged = &s_paged);
}

// the save stored as Local History does it, on the worker of the save
static void save_stored(const FileSavingWrittenCfg *save)
{
    const unsigned long long at = 1000ULL * (1ULL + *(const unsigned int *)save->context);
    const int stored = EMBED_CALL(cli_history_long_save, CliHistoryLongCfg, .folder = s_folder, .stamps = s_stamps,
                                  .count = s_count, .save = save, .at = at);
    EMBED_ATOMIC_STORE(&s_stored, stored ? 1u : 0u);
}

// the stamps of the records that are there after a save at `at`, as a read of the folder gives them
static void stamps_read(void)
{
    unsigned int count = 0u;
    for (unsigned long long at = 1000ULL; at <= (1000ULL * LONG_STAMPS); at += 1000ULL)
    {
        for (unsigned long long each = at; each <= (at + 1ULL); each += 1ULL)
        {
            unsigned long long size = 0ULL;
            VerbaLinea line = {s_read[0], PATH_MAX_LEN, 0ULL};
            mmgr_line_put(&line, path_of("", each));
            mmgr_line_put(&line, ".back");
            (void)mmgr_line_finish(&line);
            if (platform_file_size(s_read[0], &size))
            {
                TEST_ASSERT_LESS_THAN_UINT(LONG_STAMPS + 1u, count);
                s_stamps[count] = each;
                count += 1u;
            }
        }
    }
    s_count = count;
}

// the lines of the text from `from` to before `to` with `text` in their place
static void lines_put(unsigned long long from, unsigned long long to, const char *text)
{
    TEST_ASSERT_EQUAL_INT(FILE_PAGE_DONE, EMBED_CALL(file_saving_edit, FileSavingCfg, .saving = &s_saving));
    TEST_ASSERT_EQUAL_INT(FILE_PAGE_DONE, EMBED_CALL(file_paging_put, FilePagingPutCfg, .paged = &s_paged, .from = from,
                                                     .to = to, .text = text, .size = CLI_UNITY_LENGTH(text)));
}

// the save `save` of the text, with an edit in its time where `edited` is 1. The clock moves first, as the mark of a
// file has the time of its write
static void text_saved(unsigned int save, int edited)
{
    static unsigned int s_save;
    s_save = save;
    EMBED_CALL(query_milliseconds_internal.pause, QueryMillisecondsCtx, .milliseconds = 8u);
    TEST_ASSERT_EQUAL_INT(FILE_PAGE_DONE, EMBED_CALL(file_saving_begin, FileSavingCfg, .saving = &s_saving,
                                                     .written = save_stored, .context = &s_save));
    if (edited)
    {
        lines_put(save, save + 1ULL, "in the time of the save\n");
    }
    EMBED_CALL(file_saving_ended, FileSavingCfg, .saving = &s_saving);
    TEST_ASSERT_EQUAL_INT(FILE_SAVING_DONE, EMBED_CALL(file_saving_state, FileSavingCfg, .saving = &s_saving));
    TEST_ASSERT_EQUAL_UINT32(1u, EMBED_ATOMIC_LOAD(&s_stored));
    stamps_read();
}

// 4000 lines, open as the text of the case
static void text_made(void)
{
    VerbaLinea text = {s_text, EMBED_SIZEOF(s_text), 0ULL};
    for (unsigned int at = 0u; at < 4000u; at += 1u)
    {
        mmgr_line_put(&text, "the line of number ");
        mmgr_line_decimal(&text, at, 1u);
        mmgr_line_ch(&text, '\n');
    }
    const unsigned long long size = mmgr_line_finish(&text);
    TEST_ASSERT_NOT_EQUAL_UINT64(0ULL, size);
    TEST_ASSERT_TRUE(platform_file_written(path_of("long.txt", 0ULL), s_text, size));
    text_opened();
}

// the text of the stamp `at` made from the records, into the file `made`: 1, or 0
static int text_made_of(unsigned long long at)
{
    return EMBED_CALL(cli_history_long_write, CliHistoryLongCfg, .folder = s_folder, .stamps = s_stamps,
                      .count = s_count, .path = path_of("long.txt", 0ULL), .to = path_of("made", 0ULL), .at = at);
}

static unsigned int oldest_of(void)
{
    return EMBED_CALL(cli_history_long_oldest, CliHistoryLongCfg, .folder = s_folder, .stamps = s_stamps,
                      .count = s_count, .path = path_of("long.txt", 0ULL));
}

// the size of the record at the place `at`
static unsigned long long record_size(unsigned int at)
{
    unsigned long long size = 0ULL;
    VerbaLinea line = {s_read[0], PATH_MAX_LEN, 0ULL};
    mmgr_line_put(&line, path_of("", s_stamps[at]));
    mmgr_line_put(&line, ".back");
    (void)mmgr_line_finish(&line);
    TEST_ASSERT_TRUE(platform_file_size(s_read[0], &size));
    return size;
}

void test_each_save_of_a_text_comes_back_from_the_file_and_the_records(void)
{
    unsigned int state = 521288629u;
    text_made();
    file_copied(path_of("long.txt", 0ULL), path_of("copy", 1000ULL));
    for (unsigned int save = 0u; save < LONG_SAVES; save += 1u)
    {
        for (unsigned int edit = 0u; edit <= (save % 4u); edit += 1u)
        {
            state = (state * 1664525u) + 1013904223u;
            const unsigned long long total = file_paging_total(&(FilePagingCfg){.paged = &s_paged, .done = &s_open});
            const unsigned long long from = (state >> 8u) % (unsigned int)(total - 40ULL);
            lines_put(from, from + ((state >> 20u) % 30u), ((state >> 28u) < 4u) ? "" : "a line put\nand one more\n");
        }
        text_saved(save, (save % 3u) == 1u);
        // the first save leaves two records, the file before it and the save
        file_copied(path_of("long.txt", 0ULL), path_of("copy", (save == 0u) ? 1001ULL : 1000ULL * (save + 1ULL)));
    }
    TEST_ASSERT_EQUAL_UINT(LONG_STAMPS, s_count);
    TEST_ASSERT_EQUAL_UINT(0u, oldest_of());
    unsigned long long bytes = 0ULL;
    for (unsigned int at = 0u; at < s_count; at += 1u)
    {
        TEST_ASSERT_TRUE(text_made_of(s_stamps[at]));
        files_same(path_of("copy", s_stamps[at]), path_of("made", 0ULL));
        bytes += record_size(at);
    }
    // all the records together take less than one copy of the file
    TEST_ASSERT_LESS_THAN_UINT64(file_read(path_of("long.txt", 0ULL), 0u), bytes);
    // a stamp of no record gives no text
    TEST_ASSERT_FALSE(text_made_of(77ULL));
}

void test_the_first_record_has_no_byte_of_the_file_and_a_later_one_has_the_old_line(void)
{
    text_made();
    lines_put(7ULL, 8ULL, "seven\n");
    text_saved(0u, 0);
    TEST_ASSERT_EQUAL_UINT(2u, s_count);
    TEST_ASSERT_EQUAL_UINT64(48ULL, record_size(0u));
    TEST_ASSERT_LESS_THAN_UINT64(160ULL, record_size(1u));
}

void test_a_save_that_changes_nothing_adds_no_record_and_the_older_ones_still_fit(void)
{
    text_made();
    file_copied(path_of("long.txt", 0ULL), path_of("copy", 1000ULL));
    lines_put(7ULL, 8ULL, "seven\n");
    text_saved(0u, 0);
    text_saved(1u, 0);
    TEST_ASSERT_EQUAL_UINT(2u, s_count);
    TEST_ASSERT_EQUAL_UINT(0u, oldest_of());
    TEST_ASSERT_TRUE(text_made_of(1000ULL));
    files_same(path_of("copy", 1000ULL), path_of("made", 0ULL));
}

void test_a_file_that_another_program_changed_starts_its_history_again(void)
{
    text_made();
    lines_put(7ULL, 8ULL, "seven\n");
    text_saved(0u, 0);
    text_let_go();
    EMBED_CALL(query_milliseconds_internal.pause, QueryMillisecondsCtx, .milliseconds = 8u);
    TEST_ASSERT_TRUE(platform_file_appended(path_of("long.txt", 0ULL), "apart\n", 6ULL));
    // no record gives a text that the file never had
    TEST_ASSERT_EQUAL_UINT(s_count, oldest_of());
    TEST_ASSERT_FALSE(text_made_of(1000ULL));
    file_copied(path_of("long.txt", 0ULL), path_of("copy", 5000ULL));
    text_opened();
    lines_put(9ULL, 10ULL, "nine\n");
    text_saved(4u, 0);
    TEST_ASSERT_EQUAL_UINT(2u, s_count);
    TEST_ASSERT_EQUAL_UINT64(5000ULL, s_stamps[0]);
    TEST_ASSERT_TRUE(text_made_of(5000ULL));
    files_same(path_of("copy", 5000ULL), path_of("made", 0ULL));
}

void test_the_oldest_records_can_go_and_a_damaged_one_ends_the_way_back(void)
{
    text_made();
    for (unsigned int save = 0u; save < 5u; save += 1u)
    {
        lines_put(save, save + 1ULL, "changed\n");
        text_saved(save, 0);
        file_copied(path_of("long.txt", 0ULL), path_of("copy", (save == 0u) ? 1001ULL : 1000ULL * (save + 1ULL)));
    }
    TEST_ASSERT_EQUAL_UINT(6u, s_count);
    for (unsigned int at = 0u; at < 2u; at += 1u)
    {
        VerbaLinea line = {s_read[0], PATH_MAX_LEN, 0ULL};
        mmgr_line_put(&line, path_of("", s_stamps[at]));
        mmgr_line_put(&line, ".back");
        (void)mmgr_line_finish(&line);
        TEST_ASSERT_TRUE(platform_file_removed(s_read[0]));
    }
    stamps_read();
    TEST_ASSERT_EQUAL_UINT(4u, s_count);
    TEST_ASSERT_EQUAL_UINT(0u, oldest_of());
    TEST_ASSERT_TRUE(text_made_of(s_stamps[0]));
    files_same(path_of("copy", s_stamps[0]), path_of("made", 0ULL));
    // the second record cut short: the texts after it come back, and the one before it does not
    VerbaLinea line = {s_read[0], PATH_MAX_LEN, 0ULL};
    mmgr_line_put(&line, path_of("", s_stamps[1]));
    mmgr_line_put(&line, ".back");
    (void)mmgr_line_finish(&line);
    TEST_ASSERT_TRUE(platform_file_written(s_read[0], "TABBACK1", 8ULL));
    TEST_ASSERT_EQUAL_UINT(2u, oldest_of());
    TEST_ASSERT_FALSE(text_made_of(s_stamps[0]));
    TEST_ASSERT_TRUE(text_made_of(s_stamps[2]));
    files_same(path_of("copy", s_stamps[2]), path_of("made", 0ULL));
}

void test_a_change_that_keeps_the_size_of_the_file_starts_its_history_again_too(void)
{
    text_made();
    lines_put(7ULL, 8ULL, "seven\\n");
    text_saved(0u, 0);
    text_let_go();
    EMBED_CALL(query_milliseconds_internal.pause, QueryMillisecondsCtx, .milliseconds = 8u);
    TEST_ASSERT_TRUE(platform_file_written_at(path_of("long.txt", 0ULL), 0ULL, "THE", 3ULL));
    TEST_ASSERT_EQUAL_UINT(s_count, oldest_of());
    file_copied(path_of("long.txt", 0ULL), path_of("copy", 5000ULL));
    text_opened();
    lines_put(9ULL, 10ULL, "nine\\n");
    text_saved(4u, 0);
    TEST_ASSERT_EQUAL_UINT(2u, s_count);
    TEST_ASSERT_EQUAL_UINT64(5000ULL, s_stamps[0]);
    TEST_ASSERT_TRUE(text_made_of(5000ULL));
    files_same(path_of("copy", 5000ULL), path_of("made", 0ULL));
}

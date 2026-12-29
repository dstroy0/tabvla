// tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
// SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
// test_history_back.c: the cases of one source, named below.
// Each function of the source gets a case that shows what it does. The source:
// ui/cli/src/editor/history_back.c
#include "base/callback_cfg/callback_cfg.h"
#include "ui/cli/src/editor/history_back.h"
#include "utils/test/src/ui/cli/unit/support/cli_unity.h"

// the saves of a case, and the most records that they leave
#define LONG_SAVES 40u
#define LONG_STAMPS (LONG_SAVES + 1u)

static char s_folder[PATH_MAX_LEN];
static char s_text[1u << 18u];
static char s_read[2][1u << 21u];
static CliHistorySpill s_spill;
static FilePaged s_paged;
static FileSaving s_saving;
static int s_open;
static unsigned long long s_stamps[LONG_STAMPS + 1u];
static unsigned int s_count;
static embed_atomic_u32 s_stored;

void setUp(void)
{
    cli_unity_begun();
    cli_unity_folder("history_back", s_folder);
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
    // no call of a case takes more of the pool than the one cell, whatever its file and its changes are
    TEST_ASSERT_LESS_OR_EQUAL_UINT64(CLI_BACK_CELL, mmgr_owner_high_water(g_editor_owner));
    TEST_ASSERT_NOT_EQUAL_UINT64(0ULL, mmgr_owner_high_water(g_editor_owner));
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
                                                     .shadow = path_of("shadow", 0ULL), .owner = g_view_owner));
    s_open = 1;
    EMBED_CALL(file_paging_index_read, FilePagingCfg, .paged = &s_paged);
}

// a range of the save spilled, and the save stored, as Local History does it on the worker of the save
static void range_taken(const FilePageTakenCfg *args)
{
    if (!s_spill.begun)
    {
        (void)cli_history_spill_begun(&s_spill, path_of("next.spans", 0ULL));
    }
    cli_history_spill_put(&s_spill, &args->span);
}

static void save_stored(const FileSavingWrittenCfg *save)
{
    const unsigned long long at = 1000ULL * (1ULL + *(const unsigned int *)save->context);
    const int stored = EMBED_CALL(cli_history_back_paged, CliHistoryBackCfg, .spill = &s_spill, .folder = s_folder,
                                  .stamps = s_stamps, .count = s_count, .save = save, .at = at);
    cli_history_spill_ended(&s_spill);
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
                                                     .written = save_stored, .taken = range_taken, .context = &s_save));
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
    return EMBED_CALL(cli_history_back_write, CliHistoryBackCfg, .folder = s_folder, .stamps = s_stamps,
                      .count = s_count, .path = path_of("long.txt", 0ULL), .to = path_of("made", 0ULL), .at = at);
}

static unsigned int oldest_of(void)
{
    return EMBED_CALL(cli_history_back_oldest, CliHistoryBackCfg, .folder = s_folder, .stamps = s_stamps,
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

// the count of the changes that the record at the place `at` says that it has
static unsigned long long record_changes(unsigned int at)
{
    unsigned long long head[6] = {0ULL};
    unsigned long long got = 0ULL;
    (void)record_size(at);
    // the size left the path of the record in the buffer
    TEST_ASSERT_TRUE(platform_file_read_at(s_read[0], 0ULL, head, EMBED_SIZEOF(head), &got));
    return head[5];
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
    TEST_ASSERT_TRUE(platform_file_written(s_read[0], "TABBACK2", 8ULL));
    TEST_ASSERT_EQUAL_UINT(2u, oldest_of());
    TEST_ASSERT_FALSE(text_made_of(s_stamps[0]));
    TEST_ASSERT_TRUE(text_made_of(s_stamps[2]));
    files_same(path_of("copy", s_stamps[2]), path_of("made", 0ULL));
}

void test_a_change_that_keeps_the_size_of_the_file_starts_its_history_again_too(void)
{
    text_made();
    lines_put(7ULL, 8ULL, "seven\n");
    text_saved(0u, 0);
    text_let_go();
    EMBED_CALL(query_milliseconds_internal.pause, QueryMillisecondsCtx, .milliseconds = 8u);
    TEST_ASSERT_TRUE(platform_file_written_at(path_of("long.txt", 0ULL), 0ULL, "THE", 3ULL));
    TEST_ASSERT_EQUAL_UINT(s_count, oldest_of());
    file_copied(path_of("long.txt", 0ULL), path_of("copy", 5000ULL));
    text_opened();
    lines_put(9ULL, 10ULL, "nine\n");
    text_saved(4u, 0);
    TEST_ASSERT_EQUAL_UINT(2u, s_count);
    TEST_ASSERT_EQUAL_UINT64(5000ULL, s_stamps[0]);
    TEST_ASSERT_TRUE(text_made_of(5000ULL));
    files_same(path_of("copy", 5000ULL), path_of("made", 0ULL));
}

// `count` lines of eight bytes in the file `name`, and each second one is another line where `other` is 1
static void lines_written(const char *name, unsigned int count, int other)
{
    for (unsigned int at = 0u; at < count; at += 1u)
    {
        const char *const line = (other && ((at % 2u) == 1u)) ? "changed\n" : "as was.\n";
        memor.cpy(&(MemoriaCfg){.dst = s_read[0] + (8ULL * at), .src = line, .bytes = 8u});
    }
    TEST_ASSERT_TRUE(platform_file_written(path_of(name, 0ULL), s_read[0], 8ULL * count));
}

void test_a_hundred_thousand_changes_in_one_save_take_the_one_cell(void)
{
    const unsigned int lines = 200000u;
    lines_written("copy", lines, 0);
    lines_written("long.txt", lines, 0);
    EMBED_CALL(query_milliseconds_internal.pause, QueryMillisecondsCtx, .milliseconds = 8u);
    lines_written("new", lines, 1);
    TEST_ASSERT_TRUE(cli_history_spill_begun(&s_spill, path_of("next.spans", 0ULL)));
    for (unsigned int at = 0u; at < lines; at += 2u)
    {
        cli_history_spill_put(&s_spill, &(FilePageSpan){8ULL * at, 8ULL * at, 8ULL});
    }
    const FileSavingWrittenCfg save = {.file = path_of("long.txt", 0ULL),
                                       .adjacent = path_of("new", 0ULL),
                                       .before_size = 8ULL * lines,
                                       .after_size = 8ULL * lines,
                                       .spanned = 1};
    TEST_ASSERT_TRUE(EMBED_CALL(cli_history_back_paged, CliHistoryBackCfg, .folder = s_folder, .stamps = s_stamps,
                                .count = 0u, .save = &save, .spill = &s_spill, .at = 1000ULL));
    cli_history_spill_ended(&s_spill);
    TEST_ASSERT_TRUE(EMBED_CALL(query_from_internal.file_rename, QueryFromCtx, .from = path_of("new", 0ULL),
                                .to = path_of("long.txt", 0ULL)));
    stamps_read();
    TEST_ASSERT_EQUAL_UINT(2u, s_count);
    // the list of the changes alone is far longer than the cell
    TEST_ASSERT_GREATER_THAN_UINT64(4ULL * CLI_BACK_CELL, record_size(1u));
    TEST_ASSERT_TRUE(text_made_of(1000ULL));
    files_same(path_of("copy", 0ULL), path_of("made", 0ULL));
    TEST_ASSERT_TRUE(text_made_of(1001ULL));
    files_same(path_of("long.txt", 0ULL), path_of("made", 0ULL));
}

// the file of the case with `text` in its place, stored as the save `save` of a short file: whether it was
static int short_saved(unsigned int save, const char *text, unsigned long long size)
{
    unsigned long long mark = 0ULL;
    file_copied(path_of("long.txt", 0ULL), path_of("was", 0ULL));
    TEST_ASSERT_TRUE(file_saving_mark(path_of("long.txt", 0ULL), &mark));
    EMBED_CALL(query_milliseconds_internal.pause, QueryMillisecondsCtx, .milliseconds = 8u);
    TEST_ASSERT_TRUE(platform_file_written(path_of("long.txt", 0ULL), text, size));
    const int stored = EMBED_CALL(cli_history_back_short, CliHistoryBackCfg, .folder = s_folder, .stamps = s_stamps,
                                  .count = s_count, .was = path_of("was", 0ULL), .mark = mark,
                                  .path = path_of("long.txt", 0ULL), .at = 1000ULL * (1ULL + save));
    stamps_read();
    return stored;
}

void test_each_save_of_a_short_file_comes_back(void)
{
    static const char *const s_texts[] = {"one\ntwo\nthree\n",
                                          "one\nTWO\nthree\n",
                                          "one\nTWO\nthree\nfour\n",
                                          "TWO\nthree\nfour\n",
                                          "",
                                          "aaaa",
                                          "aaaaaa",
                                          "aaa",
                                          "baaab"};
    const unsigned int count = EMBED_SIZEOF(s_texts) / EMBED_SIZEOF(s_texts[0]);
    TEST_ASSERT_TRUE(platform_file_written(path_of("long.txt", 0ULL), s_texts[0], CLI_UNITY_LENGTH(s_texts[0])));
    for (unsigned int at = 1u; at < count; at += 1u)
    {
        TEST_ASSERT_TRUE(short_saved(at - 1u, s_texts[at], CLI_UNITY_LENGTH(s_texts[at])));
        TEST_ASSERT_EQUAL_UINT(at + 1u, s_count);
    }
    TEST_ASSERT_EQUAL_UINT(0u, oldest_of());
    for (unsigned int at = 0u; at < count; at += 1u)
    {
        unsigned long long size = 0ULL;
        TEST_ASSERT_TRUE(text_made_of(s_stamps[at]));
        TEST_ASSERT_EQUAL_UINT64(CLI_UNITY_LENGTH(s_texts[at]), file_read(path_of("made", 0ULL), 0u));
        TEST_ASSERT_TRUE((CLI_UNITY_LENGTH(s_texts[at]) == 0ULL) ||
                         (memor.cmp(&(MemoriaCfg){
                              .src = s_texts[at], .other = s_read[0], .bytes = CLI_UNITY_LENGTH(s_texts[at])}) == 0));
        TEST_ASSERT_TRUE(EMBED_CALL(cli_history_back_size, CliHistoryBackCfg, .folder = s_folder, .at = s_stamps[at],
                                    .size_out = &size));
        TEST_ASSERT_EQUAL_UINT64(CLI_UNITY_LENGTH(s_texts[at]), size);
    }
}

void test_a_change_past_the_first_window_and_before_the_last_one_comes_back(void)
{
    const unsigned int size = (5u * (unsigned int)CLI_BACK_WINDOW) + 77u;
    memor.set(&(MemoriaCfg){.dst = s_text, .val = 'a', .bytes = EMBED_SIZEOF(s_text)});
    memor.set(&(MemoriaCfg){.dst = s_read[1], .val = 'a', .bytes = size});
    TEST_ASSERT_TRUE(platform_file_written(path_of("long.txt", 0ULL), s_read[1], size));
    file_copied(path_of("long.txt", 0ULL), path_of("copy", 0ULL));
    s_read[1][(2u * CLI_BACK_WINDOW) + 5u] = 'b';
    s_read[1][(3u * CLI_BACK_WINDOW) - 9u] = 'b';
    TEST_ASSERT_TRUE(short_saved(0u, s_read[1], size));
    TEST_ASSERT_TRUE(text_made_of(1000ULL));
    files_same(path_of("copy", 0ULL), path_of("made", 0ULL));
    TEST_ASSERT_LESS_THAN_UINT64(CLI_BACK_WINDOW + 256ULL, record_size(1u));
}

void test_a_short_save_that_changes_nothing_starts_a_history_of_one_record(void)
{
    TEST_ASSERT_TRUE(platform_file_written(path_of("long.txt", 0ULL), "one\n", 4ULL));
    TEST_ASSERT_TRUE(short_saved(0u, "one\n", 4ULL));
    TEST_ASSERT_EQUAL_UINT(1u, s_count);
    TEST_ASSERT_TRUE(short_saved(1u, "one\n", 4ULL));
    TEST_ASSERT_EQUAL_UINT(1u, s_count);
    TEST_ASSERT_EQUAL_UINT(0u, oldest_of());
}

static unsigned int next_random(unsigned int *state, unsigned int most)
{
    *state = (*state * 1664525u) + 1013904223u;
    return (*state >> 8u) % most;
}

// the bytes of the file that two writes take from, and the most ranges and bytes of one write
#define CHANGES_FILE 400u
#define CHANGES_SPANS 64u
#define CHANGES_BYTES 1200u

// A write made of random ranges of a file, with new bytes between some of them. `source` has the byte of the file that
// each byte of the write is, and one past the file for a new byte. The count of the ranges, and the bytes into `size`
static unsigned long long ranges_made(FilePageSpan *span, unsigned int *source, unsigned long long *size,
                                      unsigned int *state)
{
    unsigned long long count = 0ULL;
    unsigned long long from = 0ULL;
    *size = 0ULL;
    while ((from < CHANGES_FILE) && (count < CHANGES_SPANS))
    {
        const unsigned int fresh = (next_random(state, 3u) == 0u) ? next_random(state, 9u) : 0u;
        for (unsigned int at = 0u; at < fresh; at += 1u)
        {
            source[*size] = CHANGES_FILE;
            *size += 1ULL;
        }
        from += (next_random(state, 2u) == 0u) ? next_random(state, 20u) : 0u;
        const unsigned long long rest = (from < CHANGES_FILE) ? CHANGES_FILE - from : 0ULL;
        const unsigned long long wish = 1ULL + next_random(state, 40u);
        const unsigned long long take = (wish < rest) ? wish : rest;
        if (take != 0ULL)
        {
            span[count] = (FilePageSpan){from, *size, take};
            count += 1ULL;
        }
        for (unsigned long long at = 0ULL; at < take; at += 1ULL)
        {
            source[*size] = (unsigned int)(from + at);
            *size += 1ULL;
        }
        from += take;
    }
    return count;
}

// The bytes of a write into the file `name`. Each byte of the file taken shows its place there, and a new one is a dot
static void write_made(const char *name, const unsigned int *source, unsigned long long size)
{
    for (unsigned long long at = 0ULL; at < size; at += 1ULL)
    {
        s_text[at] = (source[at] == CHANGES_FILE) ? '.' : (char)('0' + (source[at] % 70u));
    }
    TEST_ASSERT_TRUE(platform_file_written(path_of(name, 0ULL), s_text, size));
}

// The save of the write of `span`, put in the place of the file. The ranges are of the file before the save, or of the
// one before the last save where `saved` is 1
static void ranges_saved(const FilePageSpan *span, unsigned long long spans, unsigned long long at, int saved)
{
    FileSavingWrittenCfg save = {
        .file = path_of("long.txt", 0ULL), .adjacent = path_of("new", 0ULL), .saved = saved, .spanned = 1};
    TEST_ASSERT_TRUE(platform_file_size(save.file, &save.before_size));
    TEST_ASSERT_TRUE(platform_file_size(save.adjacent, &save.after_size));
    TEST_ASSERT_TRUE(cli_history_spill_begun(&s_spill, path_of("next.spans", 0ULL)));
    for (unsigned long long each = 0ULL; each < spans; each += 1ULL)
    {
        cli_history_spill_put(&s_spill, &span[each]);
    }
    TEST_ASSERT_TRUE(EMBED_CALL(cli_history_back_paged, CliHistoryBackCfg, .folder = s_folder, .stamps = s_stamps,
                                .count = s_count, .save = &save, .spill = &s_spill, .at = at));
    cli_history_spill_ended(&s_spill);
    TEST_ASSERT_TRUE(EMBED_CALL(query_from_internal.file_rename, QueryFromCtx, .from = path_of("new", 0ULL),
                                .to = path_of("long.txt", 0ULL)));
    stamps_read();
}

void test_a_record_has_the_bytes_that_two_writes_of_one_file_do_not_share_alone(void)
{
    static FilePageSpan s_span[2][CHANGES_SPANS];
    static unsigned int s_source[2][CHANGES_BYTES];
    static unsigned char s_has[CHANGES_FILE + 1u];
    unsigned int state = 362436069u;
    for (unsigned int round = 0u; round < 300u; round += 1u)
    {
        unsigned long long size[2] = {0ULL, 0ULL};
        unsigned long long spans[2] = {0ULL, 0ULL};
        cli_unity_folder("history_back", s_folder);
        s_count = 0u;
        for (unsigned int at = 0u; at < CHANGES_FILE; at += 1u)
        {
            s_source[0][at] = at;
        }
        write_made("long.txt", s_source[0], CHANGES_FILE);
        for (unsigned int side = 0u; side < 2u; side += 1u)
        {
            spans[side] = ranges_made(s_span[side], s_source[side], &size[side], &state);
            write_made("new", s_source[side], size[side]);
            if (side == 0u)
            {
                file_copied(path_of("new", 0ULL), path_of("copy", 0ULL));
            }
            // the sizes of two files of one round can be the same, and the times too where no pause goes between
            EMBED_CALL(query_milliseconds_internal.pause, QueryMillisecondsCtx, .milliseconds = 1u);
            ranges_saved(s_span[side], spans[side], 1000ULL * (side + 1ULL), side == 1u);
        }
        memor.set(&(MemoriaCfg){.dst = s_has, .val = 0, .bytes = EMBED_SIZEOF(s_has)});
        for (unsigned long long at = 0ULL; at < size[1]; at += 1ULL)
        {
            s_has[s_source[1][at]] = 1u;
        }
        unsigned long long gone = 0ULL;
        for (unsigned long long at = 0ULL; at < size[0]; at += 1ULL)
        {
            gone += ((s_source[0][at] == CHANGES_FILE) || !s_has[s_source[0][at]]) ? 1ULL : 0ULL;
        }
        TEST_ASSERT_EQUAL_UINT(3u, s_count);
        TEST_ASSERT_TRUE(text_made_of(1001ULL));
        files_same(path_of("copy", 0ULL), path_of("made", 0ULL));
        // the record is its head, its changes and the bytes that the new write has no more
        TEST_ASSERT_EQUAL_UINT64(gone, (record_size(2u) - 48ULL) - (32ULL * record_changes(2u)));
    }
}

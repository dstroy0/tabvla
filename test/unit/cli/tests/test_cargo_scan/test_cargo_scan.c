// tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
// SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
// test_cargo_scan.c: the cases of one source, named below.
// Each function of the source gets a case that shows what it does. The source:
// src/cli/tests/cargo_scan.c
//
// Its cases come from the first suite test_cargo_tests.
//
// test_cargo_tests.c: a tree's Rust tests: tests are found past strings, comments and lifetimes, a package's targets
// and modules name each test, and the harness's report places each result and failure
#include "base/callback_cfg/callback_cfg.h"
#include "text/text.h"
#include "src/cli/tests/cargo_report.h"
#include "src/cli/tests/cargo_scan.c"
#include "test/support/cli/cli_unity.h"

static char s_scanned_tests[1024];

static char s_scanned_mods[1024];

static unsigned long long s_scanned_tests_size;

static unsigned long long s_scanned_mods_size;

// a sample's items scanned into s_scanned_tests and s_scanned_mods; the scan's memory is left for the test to read and
// release
static void sample_scanned(void)
{
    static const char s_text[] =
        "\n//! #[test] fn not_in_a_comment() {}\nmod outer;\n/* #[test]\n   fn not_in_a_block() {} */\nfn "
        "helper<'a>(text: &'a str) -> char { let _ = \"#[test] fn not_in_a_string() {}\"; let _ = r#\"fn raw() { "
        "#[test] "
        "}\"#; '{' }\n\n#[cfg(test)]\nmod tests {\n    use super::*;\n\n    #[test]\n    fn one() {}\n\n    "
        "#[tokio::test]\n    async fn two() {}\n\n    #[test]\n    #[should_panic(expected = \"no {\")]\n    pub fn "
        "three() { let _ = '}'; }\n\n    fn not_a_test() {}\n\n    mod deeper {\n        mod inner_file;\n        "
        "#[test]\n        fn four() {}\n    }\n}\n\n#[test]\nfn five() {}\n";
    g_platform_guard->buf_release(s_cli_cargo_scan.tokens, g_cargo_owner);
    g_platform_guard->buf_release(s_cli_cargo_scan.items, g_cargo_owner);
    memor.set(&(MemoriaCfg){.dst = &s_cli_cargo_scan, .val = 0, .bytes = EMBED_SIZEOF(s_cli_cargo_scan)});
    EMBED_CALL(cli_cargo_tests_internal.cargo_tokens, CliCargoTestsCtx, .text = s_text,
               .size = EMBED_SIZEOF(s_text) - 1u);
    const unsigned int count = EMBED_CALL(cli_cargo_tests_internal.cargo_scan, CliCargoTestsCtx, .text = s_text);
    VerbaLinea test_line = {s_scanned_tests, EMBED_SIZEOF(s_scanned_tests), 0ULL};
    VerbaLinea mod_line = {s_scanned_mods, EMBED_SIZEOF(s_scanned_mods), 0ULL};
    for (unsigned int at = 0u; at < count; at += 1u)
    {
        const CliRustItem *const item = &s_cli_cargo_scan.items[at];
        const char *const inline_names = s_cli_cargo_scan.names + item->inline_names;
        VerbaLinea *const line = item->test ? &test_line : &mod_line;
        mmgr_line_put(line, (line->at > 0ULL) ? "|" : "");
        mmgr_line_put(line, inline_names);
        mmgr_line_put(line, (inline_names[0] != '\0') ? "::" : "");
        mmgr_line_put(line, s_cli_cargo_scan.names + item->name);
        if (item->test)
        {
            mmgr_line_ch(line, ' ');
            mmgr_line_decimal(line, item->line, 1u);
        }
    }
    s_scanned_tests_size = test_line.at;
    s_scanned_mods_size = mod_line.at;
}

// a name of a folder entry as Windows can give it: 200 characters of three bytes each, with `end` after them
static void long_name_written(char *out, unsigned long long capacity, const char *end)
{
    VerbaLinea line = {out, capacity, 0ULL};
    for (unsigned int at = 0u; at < 200u; at += 1u)
    {
        mmgr_line_put(&line, "\xe6\x97\xa5");
    }
    mmgr_line_put(&line, end);
    TEST_ASSERT_NOT_EQUAL(0ULL, mmgr_line_finish(&line));
}

void setUp(void)
{
    cli_unity_begun();
}

void tearDown(void)
{
}

void test_tests_are_found_end_strings_comments_and_lifetimes(void)
{
    sample_scanned();
    g_platform_guard->buf_release(s_cli_cargo_scan.tokens, g_cargo_owner);
    g_platform_guard->buf_release(s_cli_cargo_scan.items, g_cargo_owner);
    memor.set(&(MemoriaCfg){.dst = &s_cli_cargo_scan, .val = 0, .bytes = EMBED_SIZEOF(s_cli_cargo_scan)});
    CLI_TEST_ASSERT_TEXT("tests::one 12|tests::two 15|tests::three 19|tests::deeper::four 26|five 31", s_scanned_tests,
                         s_scanned_tests_size);
}

void test_the_modules_a_file_names_are_found(void)
{
    sample_scanned();
    g_platform_guard->buf_release(s_cli_cargo_scan.tokens, g_cargo_owner);
    g_platform_guard->buf_release(s_cli_cargo_scan.items, g_cargo_owner);
    memor.set(&(MemoriaCfg){.dst = &s_cli_cargo_scan, .val = 0, .bytes = EMBED_SIZEOF(s_cli_cargo_scan)});
    CLI_TEST_ASSERT_TEXT("outer|tests::deeper::inner_file", s_scanned_mods, s_scanned_mods_size);
}

void test_the_tokens_cell_is_the_size_of_their_count(void)
{
    sample_scanned();
    const unsigned int capacity = s_cli_cargo_scan.token_capacity;
    const unsigned int count = s_cli_cargo_scan.token_count;
    g_platform_guard->buf_release(s_cli_cargo_scan.tokens, g_cargo_owner);
    g_platform_guard->buf_release(s_cli_cargo_scan.items, g_cargo_owner);
    memor.set(&(MemoriaCfg){.dst = &s_cli_cargo_scan, .val = 0, .bytes = EMBED_SIZEOF(s_cli_cargo_scan)});
    TEST_ASSERT_EQUAL_UINT(count, capacity);
    TEST_ASSERT_NOT_EQUAL(0u, count);
}

void test_every_cell_of_the_scan_is_released(void)
{
    sample_scanned();
    g_platform_guard->buf_release(s_cli_cargo_scan.tokens, g_cargo_owner);
    g_platform_guard->buf_release(s_cli_cargo_scan.items, g_cargo_owner);
    memor.set(&(MemoriaCfg){.dst = &s_cli_cargo_scan, .val = 0, .bytes = EMBED_SIZEOF(s_cli_cargo_scan)});
    TEST_ASSERT_EQUAL_UINT64(0ULL, mmgr_owner_in_use(g_cargo_owner));
}

void test_a_target_whose_name_passes_the_room_of_a_name_is_left_out(void)
{
    // the entry after the first shows a write past the end of the first
    static CliCargoFirst s_entries[2];
    char name[PATH_MAX_LEN];
    char file[PATH_MAX_LEN];
    char dir[PATH_MAX_LEN];
    cli_unity_folder("cargo_scan_long", dir);
    s_targets.entries = s_entries;
    s_targets.entry_capacity = 2u;
    s_targets.entry_count = 0u;
    s_targets.folder = dir;
    s_targets.dir = "examples";
    long_name_written(file, EMBED_SIZEOF(file), ".rs");
    found_entry(&(EachNameIsFolderCfg){.context = EMBED_NULL, .name = file, .is_folder = 0});
    TEST_ASSERT_EQUAL_UINT(0u, s_targets.entry_count);
#if defined(_WIN32)
    char inside[PATH_MAX_LEN];
    char folder[PATH_MAX_LEN];
    long_name_written(name, EMBED_SIZEOF(name), "");
    VerbaLinea line = {inside, EMBED_SIZEOF(inside), 0ULL};
    mmgr_line_put(&line, "examples/");
    mmgr_line_put(&line, name);
    TEST_ASSERT_NOT_EQUAL(0ULL, mmgr_line_finish(&line));
    EMBED_CALL(root_internal.full, JupyterRootCtx, .root = dir, .relative = inside, .joined = folder);
    TEST_ASSERT_TRUE(EMBED_CALL(query_folder_context_internal.folder_init, QueryFolderContextCtx, .folder = folder));
    mmgr_line_put(&line, "/main.rs");
    TEST_ASSERT_NOT_EQUAL(0ULL, mmgr_line_finish(&line));
    cli_unity_file(dir, inside, "fn main() {}\n");
    found_entry(&(EachNameIsFolderCfg){.context = EMBED_NULL, .name = name, .is_folder = 1});
    TEST_ASSERT_EQUAL_UINT(0u, s_targets.entry_count);
#else
    (void)name;
#endif
    s_targets = (CliCargoTargets){0};
}

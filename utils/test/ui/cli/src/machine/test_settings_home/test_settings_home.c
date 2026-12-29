// tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
// SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
// test_settings_home.c: the cases of one source, named below.
// Each function of the source gets a case that shows what it does. The source:
// ui/cli/src/machine/settings_home.c
//
// Each case works in a folder for settings of its own, which the system's variable names. The reader's folder is not
// in reach
#include "ui/cli/src/machine/settings_home.h"
#include "utils/test/src/ui/cli/unit/support/cli_unity.h"

// the system's folder for settings of the case, tabvla's folder in it, and the folder that it shares
static char s_base[PATH_MAX_LEN];
static char s_own[PATH_MAX_LEN];
static char s_also[PATH_MAX_LEN];

static char s_text[1u << 14u];

static void environment_put(const char *name, const char *value)
{
    TEST_ASSERT_TRUE(EMBED_CALL(query_name_internal.environment_set, QueryNameCtx, .name = name, .value = value));
}

// `folder`/`name` into `path`, sized for PATH_MAX_LEN
static const char *joined(const char *folder, const char *name, char *path)
{
    VerbaLinea line = {path, PATH_MAX_LEN, 0ULL};
    mmgr_line_put(&line, folder);
    mmgr_line_ch(&line, '/');
    mmgr_line_put(&line, name);
    TEST_ASSERT_TRUE(mmgr_line_finish(&line) != 0ULL);
    return path;
}

static void folder_put(const char *path)
{
    TEST_ASSERT_TRUE(EMBED_CALL(query_folder_context_internal.folder_init, QueryFolderContextCtx, .folder = path));
}

static void file_put(const char *folder, const char *name, const char *text)
{
    char path[PATH_MAX_LEN];
    TEST_ASSERT_TRUE(EMBED_CALL(query_path_bytes_size_internal.file_write, QueryPathBytesSizeCtx,
                                .path = joined(folder, name, path), .bytes = text,
                                .size = cellul.len(&(CatenaFinitaCfg){.src = text, .cap = POOL_BYTES})));
}

// the text of the file `folder`/`name`, in the suite's one buffer
static const char *file_text(const char *folder, const char *name)
{
    char path[PATH_MAX_LEN];
    const unsigned long long size =
        platform_file_sized_read(joined(folder, name, path), (unsigned char *)s_text, EMBED_SIZEOF(s_text) - 1u);
    TEST_ASSERT_TRUE_MESSAGE(size != PLATFORM_UNREAD, path);
    s_text[size] = '\0';
    return s_text;
}

static int is_there(const char *folder, const char *name)
{
    char path[PATH_MAX_LEN];
    (void)joined(folder, name, path);
    return EMBED_CALL(query_path_seconds_internal.is_file, QueryPathSecondsCtx, .path = path) ||
           EMBED_CALL(query_path_seconds_internal.is_folder, QueryPathSecondsCtx, .path = path);
}

static void entry_counted(const EachNameIsFolderCfg *args)
{
    *(unsigned int *)args->context += 1u;
}

// the entries of the system's folder for settings, a copy that stopped among them
static unsigned int base_entries(void)
{
    unsigned int count = 0u;
    TEST_ASSERT_TRUE(EMBED_CALL(query_folder_each_internal.folder_each, QueryFolderEachCtx, .folder = s_base,
                                .each = entry_counted, .context_bytess = &count));
    return count;
}

static int home_init(void)
{
    char folder[PATH_MAX_LEN];
    return EMBED_CALL(settings_home.init, SettingsHomeCfg, .folder_out = folder);
}

void setUp(void)
{
    cli_unity_begun();
    cli_unity_folder("settings_home", s_base);
    (void)joined(s_base, "tabvla", s_own);
    (void)joined(s_base, "orior", s_also);
    // a program that has no value for the variable takes the system's folder
    environment_put("TABVLA_HOME", "");
    environment_put("APPDATA", s_base);
    environment_put("XDG_CONFIG_HOME", s_base);
}

void tearDown(void)
{
    environment_put("TABVLA_HOME", "");
}

void test_the_first_start_copies_the_files_and_the_folders(void)
{
    char themes[PATH_MAX_LEN];
    char own_themes[PATH_MAX_LEN];
    folder_put(joined(s_also, "themes/dark", themes));
    file_put(s_also, "settings.json", "{\"a\": 1}");
    file_put(themes, "one.json", "{\"ink\": 2}");
    TEST_ASSERT_TRUE(home_init());
    TEST_ASSERT_EQUAL_STRING("{\"a\": 1}", file_text(s_own, "settings.json"));
    TEST_ASSERT_EQUAL_STRING("{\"ink\": 2}", file_text(joined(s_own, "themes/dark", own_themes), "one.json"));
}

void test_the_folder_orior_stays_as_it_is(void)
{
    folder_put(s_also);
    file_put(s_also, "settings.json", "{\"a\": 1}");
    TEST_ASSERT_TRUE(home_init());
    TEST_ASSERT_EQUAL_STRING("{\"a\": 1}", file_text(s_also, "settings.json"));
    TEST_ASSERT_EQUAL_UINT(2u, base_entries());
}

void test_the_copy_leaves_out_the_windows_and_r2d(void)
{
    char folder[PATH_MAX_LEN];
    folder_put(joined(s_also, "windows", folder));
    file_put(folder, "1.window", "x");
    folder_put(joined(s_also, "r2d", folder));
    file_put(s_also, "settings.json", "{}");
    TEST_ASSERT_TRUE(home_init());
    TEST_ASSERT_TRUE(is_there(s_own, "settings.json"));
    TEST_ASSERT_FALSE(is_there(s_own, "windows"));
    TEST_ASSERT_FALSE(is_there(s_own, "r2d"));
}

// the folder `path` and `more` after it as a member of a settings file, into `line`
static void settings_put(VerbaLinea *line, const char *path, const char *more)
{
    char whole[PATH_MAX_LEN];
    VerbaLinea whole_line = {whole, EMBED_SIZEOF(whole), 0ULL};
    mmgr_line_put(&whole_line, path);
    mmgr_line_put(&whole_line, more);
    mmgr_line_put(line, "{\"terminal.folder\": ");
    EMBED_CALL(json_tree_text_length.json_quote, JsonTreeTextLengthCfg, .text = whole,
               .length = mmgr_line_finish(&whole_line), .out = line);
    mmgr_line_put(line, "}");
    TEST_ASSERT_TRUE(mmgr_line_finish(line) != 0ULL);
}

void test_a_path_into_the_folder_orior_goes_to_the_own_one(void)
{
    char before[2u * PATH_MAX_LEN];
    char after[2u * PATH_MAX_LEN];
    settings_put(&(VerbaLinea){before, EMBED_SIZEOF(before), 0ULL}, s_also, "/terminals");
    settings_put(&(VerbaLinea){after, EMBED_SIZEOF(after), 0ULL}, s_own, "/terminals");
    folder_put(s_also);
    file_put(s_also, "settings.json", before);
    TEST_ASSERT_TRUE(home_init());
    TEST_ASSERT_EQUAL_STRING(after, file_text(s_own, "settings.json"));
}

void test_a_path_to_another_folder_stays(void)
{
    char text[2u * PATH_MAX_LEN];
    settings_put(&(VerbaLinea){text, EMBED_SIZEOF(text), 0ULL}, s_also, "_other/terminals");
    folder_put(s_also);
    file_put(s_also, "settings.json", text);
    TEST_ASSERT_TRUE(home_init());
    TEST_ASSERT_EQUAL_STRING(text, file_text(s_own, "settings.json"));
}

void test_a_folder_that_is_there_takes_no_copy(void)
{
    folder_put(s_also);
    folder_put(s_own);
    file_put(s_also, "settings.json", "{\"a\": 1}");
    file_put(s_own, "settings.json", "{\"a\": 2}");
    TEST_ASSERT_TRUE(home_init());
    TEST_ASSERT_EQUAL_STRING("{\"a\": 2}", file_text(s_own, "settings.json"));
}

void test_the_folder_of_the_open_windows_does_not_stop_the_copy(void)
{
    // another program can start first, and put the file of its window there
    char folder[PATH_MAX_LEN];
    TEST_ASSERT_TRUE(EMBED_CALL(folder_internal.shared_folder, FolderCtx, .folder_out = folder));
    TEST_ASSERT_FALSE(cellul.eq(&(CatenaFinitaCfg){.src = folder, .other = s_own, .cap = PATH_MAX_LEN}));
    TEST_ASSERT_FALSE(cellul.eq(&(CatenaFinitaCfg){.src = folder, .other = s_also, .cap = PATH_MAX_LEN}));
    folder_put(folder);
    folder_put(s_also);
    file_put(s_also, "settings.json", "{\"a\": 1}");
    TEST_ASSERT_TRUE(home_init());
    TEST_ASSERT_EQUAL_STRING("{\"a\": 1}", file_text(s_own, "settings.json"));
}

void test_no_folder_orior_makes_none(void)
{
    TEST_ASSERT_TRUE(home_init());
    TEST_ASSERT_EQUAL_UINT(0u, base_entries());
}

void test_a_folder_that_the_reader_names_takes_no_copy(void)
{
    folder_put(s_also);
    environment_put("TABVLA_HOME", s_also);
    TEST_ASSERT_TRUE(home_init());
    TEST_ASSERT_EQUAL_UINT(1u, base_entries());
}

void test_the_copy_goes_to_any_depth(void)
{
    char deep[PATH_MAX_LEN];
    char own_deep[PATH_MAX_LEN];
    VerbaLinea line = {deep, EMBED_SIZEOF(deep), 0ULL};
    VerbaLinea own_line = {own_deep, EMBED_SIZEOF(own_deep), 0ULL};
    mmgr_line_put(&line, s_also);
    mmgr_line_put(&own_line, s_own);
    for (unsigned int at = 0u; at < 48u; at += 1u)
    {
        mmgr_line_put(&line, "/d");
        mmgr_line_put(&own_line, "/d");
    }
    TEST_ASSERT_TRUE((mmgr_line_finish(&line) != 0ULL) && (mmgr_line_finish(&own_line) != 0ULL));
    folder_put(deep);
    file_put(deep, "last.txt", "last");
    TEST_ASSERT_TRUE(home_init());
    TEST_ASSERT_EQUAL_STRING("last", file_text(own_deep, "last.txt"));
}

void test_folders_beside_each_other_go_with_their_files(void)
{
    static const char *const s_names[] = {"b", "a", "ab", "a/one", "a/two", "b/one"};
    char folder[PATH_MAX_LEN];
    for (unsigned int at = 0u; at < EMBED_SIZEOF(s_names) / EMBED_SIZEOF(s_names[0]); at += 1u)
    {
        folder_put(joined(s_also, s_names[at], folder));
        file_put(folder, "name.txt", s_names[at]);
    }
    TEST_ASSERT_TRUE(home_init());
    for (unsigned int at = 0u; at < EMBED_SIZEOF(s_names) / EMBED_SIZEOF(s_names[0]); at += 1u)
    {
        TEST_ASSERT_EQUAL_STRING(s_names[at], file_text(joined(s_own, s_names[at], folder), "name.txt"));
    }
}

void test_a_copy_that_stops_leaves_nothing_and_works_in_the_folder_orior(void)
{
    // a settings file past the bound that the copy reads
    static char s_large[(1u << 20u) + 2u];
    memor.set(&(MemoriaCfg){.dst = s_large, .val = ' ', .bytes = EMBED_SIZEOF(s_large) - 1u});
    folder_put(s_also);
    file_put(s_also, "settings.json", s_large);
    TEST_ASSERT_FALSE(home_init());
    TEST_ASSERT_EQUAL_UINT(1u, base_entries());
    char home[PATH_MAX_LEN];
    TEST_ASSERT_TRUE(EMBED_CALL(folder_internal.home_folder, FolderCtx, .folder_out = home));
    TEST_ASSERT_EQUAL_STRING(s_also, home);
}

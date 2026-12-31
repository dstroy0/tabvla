// tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
// SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
// test_files_read.c: the cases of one source, named below.
// Each function of the source gets a case that shows what it does. The source:
// src/cli/editor/files_read.c
#include "tabvla/develop/runner/runner.h"
#include "file_defs/qry/qry.h"
#include "file_defs/qry/qry_read.h"
#include "src/cli/editor/document_calls.h"
#include "src/cli/editor/archive.h"
#include "src/cli/editor/files.h"
#include "test/support/cli/cli_unity.h"

// An entry of a zip written as other tools write one: deflated or stored, its name in UTF-8 or in the DOS page
typedef struct
{
    const char *name;
    const char *data;
    unsigned long long size;
    int deflated;
    int utf8;
} ArchiveEntry;

static const ArchiveEntry s_zip_entries[4] = {{"docs/read.me", "hello from a zip\n", 17ULL, 1, 1},
                                              {"docs/", "", 0ULL, 0, 1},
                                              {"top.txt", "top", 3ULL, 0, 1},
                                              {"caf\x82.txt", "dos", 3ULL, 0, 0}};

static unsigned char s_packed[1u << 20u];

static unsigned char s_zip[1u << 16u];

static unsigned char s_directory[1u << 14u];

static char s_dir[PATH_MAX_LEN];

// `value` written little-endian in `width` bytes at `out` from `at`, `at` moved past them
static void le_written(unsigned char *out, unsigned long long *at, unsigned long long value, unsigned int width)
{
    for (unsigned int each = 0u; each < width; each += 1u)
    {
        // a byte of the value, its low eight bits
        out[*at + each] = (unsigned char)((value >> (8u * each)) & 0xffu);
    }
    *at += width;
}

// an entry's record head, a local one or the central directory's, written after the `at` bytes of `out`
static void head_written(unsigned char *out, unsigned long long *at, const ArchiveEntry *entry, unsigned long long body,
                         unsigned long long offset, int central)
{
    const unsigned long long name_size = CLI_UNITY_LENGTH(entry->name);
    const unsigned long long data_size = entry->size;
    le_written(out, at, central ? 0x02014b50ULL : 0x04034b50ULL, 4u);
    if (central)
    {
        le_written(out, at, 20ULL, 2u);
    }
    le_written(out, at, 20ULL, 2u);
    le_written(out, at, entry->utf8 ? (1ULL << 11u) : 0ULL, 2u);
    le_written(out, at, entry->deflated ? 8ULL : 0ULL, 2u);
    le_written(out, at, 0ULL, 4u);
    le_written(out, at,
               EMBED_CALL(cli_archive_bytes_size.crc32, CliArchiveBytesSizeCfg,
                          .bytes = (const unsigned char *)entry->data, .size = data_size),
               4u);
    le_written(out, at, body, 4u);
    le_written(out, at, data_size, 4u);
    le_written(out, at, name_size, 2u);
    le_written(out, at, 0ULL, 2u);
    if (central)
    {
        // the comment's length, the disk, and the inner and outer attributes
        le_written(out, at, 0ULL, 4u);
        le_written(out, at, 0ULL, 2u);
        le_written(out, at, 0ULL, 4u);
        le_written(out, at, offset, 4u);
    }
    memor.cpy(&(MemoriaCfg){.dst = out + *at, .src = entry->name, .bytes = name_size});
    *at += name_size;
}

// a zip of `count` entries into s_zip: its size
static unsigned long long zip_written(const ArchiveEntry *entries, unsigned int count)
{
    static const unsigned int s_widths[7] = {4u, 4u, 2u, 2u, 4u, 4u, 2u};
    unsigned long long at = 0ULL;
    unsigned long long directory = 0ULL;
    for (unsigned int index = 0u; index < count; index += 1u)
    {
        const ArchiveEntry *const entry = &entries[index];
        const unsigned long long data_size = entry->size;
        const unsigned long long body =
            entry->deflated
                ? EMBED_CALL(cli_archive_size.deflate, CliArchiveSizeCfg, .data = (const unsigned char *)entry->data,
                             .size = data_size, .out = s_packed, .capacity = EMBED_SIZEOF(s_packed))
                : data_size;
        const unsigned long long offset = at;
        head_written(s_zip, &at, entry, body, offset, 0);
        memor.cpy(&(MemoriaCfg){.dst = s_zip + at,
                                .src = entry->deflated ? (const void *)s_packed : (const void *)entry->data,
                                .bytes = body});
        at += body;
        head_written(s_directory, &directory, entry, body, offset, 1);
    }
    const unsigned long long start = at;
    memor.cpy(&(MemoriaCfg){.dst = s_zip + at, .src = s_directory, .bytes = directory});
    at += directory;
    const unsigned long long tail[7] = {0x06054b50ULL, 0ULL, count, count, directory, start, 0ULL};
    for (unsigned int field = 0u; field < 7u; field += 1u)
    {
        le_written(s_zip, &at, tail[field], s_widths[field]);
    }
    return at;
}

// a file of s_dir written, asserted
static void bytes_written(const char *name, const void *bytes, unsigned long long size)
{
    char path[PATH_MAX_LEN];
    EMBED_CALL(root_internal.full, JupyterRootCtx, .root = s_dir, .relative = name, .joined = path);
    TEST_ASSERT_TRUE_MESSAGE(EMBED_CALL(query_path_bytes_size_internal.file_write, QueryPathBytesSizeCtx, .path = path,
                                        .bytes = bytes, .size = size),
                             name);
}

// What the archive passes the suite's callback, compared with the text the file must be. It holds the calls,
// whether the bytes match the text, and whether a 0 follows them
typedef struct
{
    const char *required;
    unsigned int calls;
    int matched;
    int ended;
} ArchiveRead;

// a zip of four entries written at a.jar in a fresh folder
static void jar_written(void)
{
    cli_unity_folder("archive_zip", s_dir);
    bytes_written("a.jar", s_zip, zip_written(s_zip_entries, 4u));
}

void setUp(void)
{
    cli_unity_begun();
}

void tearDown(void)
{
}

// the stored text compared with the context's text, the result into the context's match
static void stored_text_held(const EachTextLengthCfg *args)
{
    ArchiveRead *const read = args->context;
    read->calls += 1u;
    read->matched = (CLI_UNITY_LENGTH(read->required) == args->length) &&
                    (memor.cmp(&(MemoriaCfg){.src = args->text, .other = read->required, .bytes = args->length}) == 0);
}

void test_a_file_in_a_zip_opens_whole_as_its_text(void)
{
    char why[1024];
    VerbaLinea err_msg = {why, EMBED_SIZEOF(why), 0ULL};
    jar_written();
    TEST_ASSERT_EQUAL_UINT(CLI_FILES_OPEN_WHOLE,
                           EMBED_CALL(cli_files_opening.open, CliFilesOpenCfg, .root = s_dir,
                                      .file = "a.jar/docs/read.me", .key = "zipped", .err_msg = &err_msg));
    ArchiveRead read = {"hello from a zip\n", 0u, 0, 0};
    TEST_ASSERT_TRUE(EMBED_CALL(document_key.text_each, DocumentKeyCfg, .key = "zipped", .each = stored_text_held,
                                .context = &read));
    TEST_ASSERT_EQUAL_UINT(1u, read.calls);
    TEST_ASSERT_TRUE(read.matched);
    EMBED_CALL(editor_document.release, DocumentCfg, .key = "zipped");
}

void test_a_file_that_ends_inside_a_character_does_not_open_as_text(void)
{
    char why[1024];
    VerbaLinea err_msg = {why, EMBED_SIZEOF(why), 0ULL};
    cli_unity_folder("files_cut", s_dir);
    bytes_written("whole.txt", "caf\xe2\x82\xac", 6ULL);
    bytes_written("end.txt", "caf\xe2\x82", 5ULL);
    bytes_written("middle.txt", "caf\xe2\x82 and more", 14ULL);
    static const char *const s_files[3] = {"whole.txt", "end.txt", "middle.txt"};
    static const unsigned int s_opened[3] = {CLI_FILES_OPEN_WHOLE, CLI_FILES_OPEN_NOT_TEXT, CLI_FILES_OPEN_NOT_TEXT};
    for (unsigned int at = 0u; at < 3u; at += 1u)
    {
        TEST_ASSERT_EQUAL_UINT_MESSAGE(s_opened[at],
                                       EMBED_CALL(cli_files_opening.open, CliFilesOpenCfg, .root = s_dir,
                                                  .file = s_files[at], .key = "cut", .err_msg = &err_msg),
                                       s_files[at]);
    }
    EMBED_CALL(editor_document.release, DocumentCfg, .key = "cut");
}

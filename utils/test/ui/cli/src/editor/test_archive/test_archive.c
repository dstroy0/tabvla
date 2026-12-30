// tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
// SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
// test_archive.c: the cases of one source, named below.
// Each function of the source gets a case that shows what it does. The source:
// ui/cli/src/editor/archive.c
#include "includes/develop/runner/runner.h"
#include "file_defs/qry/qry.h"
#include "file_defs/qry/qry_read.h"
#include "ui/cli/src/editor/document_calls.h"
#include "ui/cli/src/editor/archive.h"
#include "ui/cli/src/editor/files.h"
#include "utils/test/src/ui/cli/unit/support/cli_unity.h"

void setUp(void)
{
    cli_unity_begun();
}

void tearDown(void)
{
}

void test_a_qry_is_a_runs_file_regardless_of_case(void)
{
    TEST_ASSERT_EQUAL_INT(CLI_ARCHIVE_QRY,
                          EMBED_CALL(cli_archive.type_get, CliArchiveCfg, .name = "build/qry/query1-x.QRY"));
}

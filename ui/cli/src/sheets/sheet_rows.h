// tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
// SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
// sheet_rows.h: the rows of two sheets. One row is a plugin with the files that it opens, or a toolchain as tabvla
// finds it (sheet_rows.c)
#ifndef CLI_SHEET_ROWS_H
#define CLI_SHEET_ROWS_H
#include "sheet.h"

// each plugin, those that come with tabvla first and then the reader's, into `rows`
void cli_sheet_rows_plugins(CliSheetRows *rows);
// Each toolchain as tabvla finds it now into `rows`, under its group. With `versions` the search also asks each program
// for its version, which can take many seconds. A thread of a job can call it
void cli_sheet_rows_toolchains(CliSheetRows *rows, int versions);
// the version of each row of `from` put into the row of `rows` with the same id and the same program
void cli_sheet_rows_versions(CliSheetRows *rows, const CliSheetRows *from);

#endif

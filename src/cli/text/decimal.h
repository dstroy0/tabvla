// tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
// SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
// decimal.h: a number with a point as a whole count of its last place, written and read with no rounding of a double
// (decimal.c). A time of 1.25 seconds at 3 places is the count 1250
#ifndef DECIMAL_H
#define DECIMAL_H
#include "base/system_calls/command_line_base.h"
#include "embed_dispatch_layout.h"

typedef struct CliDecimalOutCfg CliDecimalOutCfg;
typedef struct CliDecimalTextCfg CliDecimalTextCfg;

// the most places after the point that a count of 64 bits has room for
#define CLI_DECIMAL_PLACES 19u

// The count `value` of the last of `places` places put into `out` as JSON writes a number. It has one digit after the
// point at least, and no zero at the end after that. `places` is 1 to CLI_DECIMAL_PLACES
void cli_decimal_put(const CliDecimalOutCfg *args);

// The number that `length` bytes of `text` write, as JSON writes one, into `value` as a count of the last of `places`
// places. A half of that place goes up. A number below 0 gives 0, and one past the count gives the greatest count. The
// answer is 1, or 0 with a count of 0 where the text is no number
int cli_decimal_read(const CliDecimalTextCfg *args);

struct CliDecimalOutCfg
{
    VerbaLinea *out;
    unsigned long long value;
    unsigned int places;
};

struct CliDecimalTextCfg
{
    const char *text;
    unsigned long long length;
    unsigned int places;
    unsigned long long *value;
};

typedef struct
{
    void (*put)(const CliDecimalOutCfg *args);
} CliDecimalOutNs;
EMBED_TABLE_LAYOUT(CliDecimalOutNs, put);
EMBED_TABLE_STORAGE CliDecimalOutNs cli_decimal_out EMBED_UNUSED = {
    .put = cli_decimal_put,
};

typedef struct
{
    int (*read)(const CliDecimalTextCfg *args);
} CliDecimalTextNs;
EMBED_TABLE_LAYOUT(CliDecimalTextNs, read);
EMBED_TABLE_STORAGE CliDecimalTextNs cli_decimal_text EMBED_UNUSED = {
    .read = cli_decimal_read,
};

#endif

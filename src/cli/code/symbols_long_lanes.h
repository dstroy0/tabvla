// tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
// SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
// symbols_long_lanes.h: the parts of a long file colored at the same time. Each lane takes the next part that no lane
// took, up to the last. The caller is one of the lanes, and it gets each part back in the order of the text
// (symbols_long_lanes.c)
#ifndef CODE_SYMBOLS_LONG_LANES_H
#define CODE_SYMBOLS_LONG_LANES_H
#include "symbols_effect_walk.h"
#include "symbols_long_leaves.h"

// the most parts of one round
#define CLI_LONG_ROUND 16u

// One part: `size` bytes of whole lines at `text`, of the tree's file at `path`. The text ends with them where `ended`
// is 1. The first line starts in the state `entered`, and `left` is the state after the last one.
//
// `packed` has its leaves with `leaves`, whose `bytes` are 0 where the part keeps none.
//
// `cells` has the declarations, their lines from 0 on, and `lines` counts those of the part. `colored` is 0 where the
// grammar or the cells refused the part
typedef struct
{
    const char *path;
    const char *text;
    unsigned long long size;
    int ended;
    char entered[CLI_SYMBOLS_STATE];
    char left[CLI_SYMBOLS_STATE];
    unsigned char *packed;
    CliLongLeaves leaves;
    CliTreeWalk *cells;
    unsigned int lines;
    int colored;
} CliLongPart;

// how many lanes color at the same time, the caller among them
unsigned int cli_long_lanes(void);
// The `count` parts at `part` colored. One caller at a time runs a round, and it has a pass of the pool
void cli_long_lanes_colored(CliLongPart *part, unsigned int count);
// the cells of the `count` parts at `part` given back
void cli_long_lanes_released(CliLongPart *part, unsigned int count);

#endif

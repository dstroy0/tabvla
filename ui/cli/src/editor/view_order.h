// tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
// SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
// view_order.h: the lines of a long text in order, for a text that has no room in memory. The lines come a block at a
// time. Workers sort them in parts, and each part goes into the shadow. A merge then reads the parts a window at a
// time (view_change.h)
#ifndef VIEW_ORDER_H
#define VIEW_ORDER_H
#include "view_types.h"

// The order of one text at a time. `key` names the text, whose shadow has its path at `shadow`. `stops` is a word that
// is not 0 where the order must stop. With `unique`, the lines go in the order of their bytes, for the search of those
// that repeat one before them
typedef struct
{
    const char *key;
    const char *shadow;
    const embed_atomic_u32 *stops;
    int descending;
    int unique;
} ViewOrderCfg;

// One thread makes these calls, inside its pass of the pool. A begin has its end always.
//
// the order begun
void view_order_begin(const ViewOrderCfg *args);
// `lines` lines more of `size` bytes, with a line end after each but the last of the text. 1, or 0 where it stopped
int view_order_put(const char *text, unsigned long long size, unsigned long long lines);
// The last part sorted, and the lines given to `each` of `out` in their order. `moved` has whether one changed its
// place. 1, or 0 where it stopped
int view_order_sorted(const ClipboardEachCtx *out, int *moved);
// The last part sorted, and the lines that repeat one before them marked. `moved` has whether one does. 1, or 0
// where it stopped
int view_order_repeats(int *moved);
// whether the line `line` of the text, from 0, repeats one before it
int view_order_repeated(unsigned long long line);
// the workers waited for, and each cell given back
void view_order_end(void);

#endif

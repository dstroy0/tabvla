// tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
// SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
// text_room.h: a text copied where it fits in its room, and never cut
#ifndef TEXT_ROOM_H
#define TEXT_ROOM_H
#include "base/system_calls/command_line_base.h"

// Whether `text` and its terminator fit in `room` bytes. The call reads no more than `room` bytes of the text
EMBED_INLINE int text_room_fits(const char *text, embed_word room)
{
    return cellul.len(&(CatenaFinitaCfg){.src = text, .cap = room}) < room;
}

// `text` copied whole into `out`, which has `room` bytes, one at least: 1, or 0 where it does not fit. The call never
// cuts a text. Where the text does not fit, `out` is the empty text
EMBED_INLINE int text_room_copy(char *out, embed_word room, const char *text)
{
    const embed_word length = cellul.len(&(CatenaFinitaCfg){.src = text, .cap = room});
    if (length >= room)
    {
        out[0] = '\0';
        return 0;
    }
    memor.cpy(&(MemoriaCfg){.dst = out, .src = text, .bytes = length + 1u});
    return 1;
}

#endif

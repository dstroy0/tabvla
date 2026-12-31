// tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
// SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
// path_name.h: the name at the end of a path
#ifndef PATH_NAME_H
#define PATH_NAME_H
#include "base/system_calls/command_line_base.h"
#include "text/text.h"

// The name after the last slash of `path`. A path with no slash can be one of Windows, and gives the name after its last
// backslash. A path with neither is a name itself. The answer points into `path`
EMBED_INLINE const char *path_name_at(const char *path)
{
    const unsigned long long length = cellul.len(&(CatenaFinitaCfg){.src = path, .cap = POOL_BYTES});
    const char *last = EMBED_CALL(text_byte.last, TextByteCfg, .text = path, .length_value = length, .byte = '/');
    if (last == EMBED_NULL)
    {
        last = EMBED_CALL(text_byte.last, TextByteCfg, .text = path, .length_value = length, .byte = '\\');
    }
    return (last != EMBED_NULL) ? last + 1 : path;
}

#endif

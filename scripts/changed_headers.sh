# tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
# SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
# changed_headers.sh: sourced by each script that compiles through compile_objects.sh of export. That script looks for
# changed headers in the includes of the deps. The headers of tabvla are in src, include and test, and the call here
# looks for them there.

# The objects in the folder "$1" that read a header of tabvla newer than the last compile, removed. The next
# compile_objects of that folder then compiles their sources again. An object names the headers that it read in its .d
changed_headers_dropped() {
    local objects="$1" changed
    local stamp="$objects/compiled.stamp"
    [ -f "$stamp" ] || return 0
    # each name without its folders, as compile_objects.sh compares them; sed, since the find of macOS has no -printf
    changed="$(find "$TOP/src" "$TOP/include" "$TOP/test" \( -name '*.h' -o -name '*.c' \) -newer "$stamp" -print | sed 's|.*/||')"
    [ -n "$changed" ] || return 0
    printf '%s\n' "$changed" > "$objects/changed.own"
    grep -r -l -F --include='*.d' -f "$objects/changed.own" "$objects" 2> /dev/null | sed 's/\.d$//' | tr '\n' '\0' | xargs -0 rm -f
}

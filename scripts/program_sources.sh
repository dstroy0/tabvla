# tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
# SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
# program_sources.sh: sourced by the build of a program after library.sh. It holds the list of every source that a
# program links. That is the sources of export, of base and of window, and the folders of the programs.
#
# The protocol is in LStar, and a program needs none of it. Where the checkout has deps/LStar, the programs link it and
# show its menu. Where the checkout does not have it, they build and run without it.
source "$TOP/deps/base/includes/program/build_parts/base_sources.sh"
source "$TOP/deps/window/includes/window/window_sources.sh"

# the top of LStar, or nothing where the checkout does not have it
PROTOCOL_TOP=""
PROTOCOL_MESSAGES=()
if [[ -e "$TOP/deps/LStar/includes/program/command_line/protocol_menu.json" ]]; then
    PROTOCOL_TOP="$TOP/deps/LStar"
    PROTOCOL_MESSAGES=("$PROTOCOL_TOP/includes/program/command_line/messages")
fi

# every source of includes that a program links, into LIBRARY_SOURCES
library_sources_found() {
    local source
    export_sources_found
    base_sources_found
    window_sources_found
    LIBRARY_SOURCES=()
    # The programs have rings of their own (develop/rings/rings_own.c). An archive with the default of export too would
    # give a link the first of the two
    for source in "${EXPORT_SOURCES[@]}" "${BASE_SOURCES[@]}" "${WINDOW_SOURCES[@]}"; do
        [[ "$source" = */base/rings/rings_defaults.c ]] || LIBRARY_SOURCES+=("$source")
    done
    while IFS= read -r source; do
        LIBRARY_SOURCES+=("$source")
    done < <(find "$TOP/src/develop" "$TOP/deps/tessera/includes/compute/tessera_service" -name '*.c' | sort)
    if [[ -n "$PROTOCOL_TOP" ]]; then
        while IFS= read -r source; do
            LIBRARY_SOURCES+=("$source")
        done < <(find "$PROTOCOL_TOP/includes/program/command_line" "$PROTOCOL_TOP/includes/compute/learn" \
                      "$PROTOCOL_TOP/includes/develop" -name '*.c' | sort)
    fi
}

# the toolchains that the programs know, which library_bundled bundles
LIBRARY_TOOLCHAINS="$TOP/share/toolchains.json"

# a public header of tabvla by its path under include, and a header of each dep by its path under its includes
for folder in "$TOP/include" "$TOP/deps/base/includes" "$TOP/deps/window/includes" "$TOP/deps/tessera/includes" \
    ${PROTOCOL_TOP:+"$PROTOCOL_TOP/includes"}; do
    MMGR_LIBRARY_WORDS+=(-I "$folder")
done

# tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
# SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
#
# Alpine, whose C library is musl's and not glibc's, to run tabvla's C checks on: clang and llvm's
# archiver, and the git, Python and ssh the checks reach for.

FROM alpine:3.20
# the checks run as a user of their own, who owns /tree
RUN apk add --no-cache bash build-base clang curl git llvm openssh-client python3 tar \
 && adduser -D checks \
 && install -d -o checks /tree
USER checks
WORKDIR /tree

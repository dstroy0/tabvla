# tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
# SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
#
# Fedora to run tabvla's C checks on: clang and llvm's archiver, and the git, Python and ssh the
# checks reach for.

FROM fedora:41
# the checks run as a user of their own, who owns /tree
RUN dnf install -y clang curl gcc git llvm openssh-clients procps-ng python3 \
 && dnf clean all \
 && useradd --create-home checks \
 && install -d -o checks /tree
USER checks
WORKDIR /tree

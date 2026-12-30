# tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
# SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
#
# Arch Linux, the newest of each library, to run tabvla's C checks on: clang and llvm's archiver,
# and the git, Python and ssh the checks reach for.

FROM archlinux:base-20261227.0.654923
# pacman -Syu brings each library to its newest version. The checks run as a user of their own, who owns /tree
RUN pacman -Syu --noconfirm base-devel clang curl git llvm openssh python \
 && pacman -Scc --noconfirm \
 && useradd --create-home checks \
 && install -d -o checks /tree
USER checks
WORKDIR /tree

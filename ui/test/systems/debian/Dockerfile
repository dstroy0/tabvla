# tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
# SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
#
# Debian, on x86-64 and on aarch64, to run tabvla's C checks on: clang and llvm's archiver, and
# the git, Python and ssh the checks reach for.

FROM debian:bookworm-slim
# apt gives up on a mirror that sends no answer and asks again, where its own defaults wait on. The checks run as a
# user of their own, who owns /tree
RUN printf '%s\n' \
      'Acquire::Retries "3";' \
      'Acquire::http::Timeout "30";' \
      'Acquire::https::Timeout "30";' > /etc/apt/apt.conf.d/80orior \
 && apt-get update \
 && apt-get install -y --no-install-recommends \
      build-essential \
      ca-certificates \
      clang \
      curl \
      git \
      llvm \
      openssh-client \
      python3 \
 && rm -rf /var/lib/apt/lists/* \
 && useradd --create-home checks \
 && install -d -o checks /tree
USER checks
WORKDIR /tree

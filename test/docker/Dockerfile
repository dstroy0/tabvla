# tabvla - Copyright (C) 2026 Douglas Quigg (dstroy0) <dquigg123@gmail.com>
# SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-Commercial OR LicenseRef-Educational
#
# The window's own system for its checks, on any machine that Docker runs on. It is Ubuntu with the libraries that the
# build of the window takes. It has a display of X that draws in memory, and a session bus. It has rsync, which brings
# the tree in, and ssh for the checks of the tunnels. It has the tools that the checks drive: clangd, clang and lld,
# the debuggers of lldb and gdb, debugpy and pytest.
#
# It has Ruby, which the runner generator of Unity runs on. It has TeX and Poppler, which make the pages of a LaTeX file
# and draw them. It has zstd, Node, Pyright and rust-analyzer, which the suites start. It has VNC and noVNC, which show
# the display to a browser. harness.py window check --docker runs the harness here. The harness builds the window and
# drives it through its door.
#
# BASE is the system, and LLVM is the version of its own clang. The names of the runtime and the archiver of clang
# hold that version. The pairs are Ubuntu 24.04 with 18, and Debian bookworm, the system of Raspberry Pi OS, with 14.
# Each builds for x86-64 and for arm64, as window_images.tsv names them and harness.py container builds them.

ARG BASE=ubuntu:24.04
FROM ${BASE}
ARG LLVM=18
ARG TARGETARCH
ENV DEBIAN_FRONTEND=noninteractive
# apt gives up on a mirror that stops its answers and asks again, where its own defaults wait on.
RUN printf '%s\n' \
      'Acquire::Retries "3";' \
      'Acquire::http::Timeout "30";' \
      'Acquire::https::Timeout "30";' > /etc/apt/apt.conf.d/80orior \
 && apt-get update \
 && apt-get install -y --no-install-recommends \
      at-spi2-core \
      build-essential \
      ca-certificates \
      clang \
      clang-tidy \
      clangd \
      cmake \
      cppcheck \
      curl \
      dbus \
      dbus-x11 \
      fonts-dejavu-core \
      fonts-noto-core \
      gdb \
      git \
      "libclang-rt-${LLVM}-dev" \
      libssl-dev \
      lld \
      lldb \
      "llvm-${LLVM}" \
      ninja-build \
      novnc \
      openssh-client \
      pkg-config \
      python-is-python3 \
      python3 \
      python3-debugpy \
      python3-pytest \
      rsync \
      ruby \
      websockify \
      x11vnc \
      xauth \
      xvfb \
 && rm -rf /var/lib/apt/lists/*
# lldb's debugger for editors goes by its version's name, and before LLVM 18 by lldb-vscode; tabvla looks for lldb-dap.
# The name git gives the commits a test makes in the run's tree.
RUN found="$(ls /usr/bin/lldb-dap* /usr/lib/llvm-*/bin/lldb-dap \
      /usr/bin/lldb-vscode* /usr/lib/llvm-*/bin/lldb-vscode 2>/dev/null | head -1)" \
 && test -n "$found" \
 && ln -sf "$found" /usr/local/bin/lldb-dap \
 && git config --global user.name "orior harness" \
 && git config --global user.email harness@localhost
# SonarQube for IDE, as the toolchain of the SonarQube plugin finds it. The step unpacks the extension where VS Code
# keeps its extensions, with the Java and the analyzers that it carries. On arm64 no extension carries a Java. There
# the step unpacks the extension for every platform, and links the Java 17 of the system where the carried one goes.
ARG SONARLINT=6.1.1
RUN apt-get update \
 && apt-get install -y --no-install-recommends unzip \
 && if [ "$TARGETARCH" != amd64 ]; then apt-get install -y --no-install-recommends openjdk-17-jre-headless; fi \
 && rm -rf /var/lib/apt/lists/* \
 && mkdir -p /tmp/sonarlint /root/.vscode/extensions \
 && if [ "$TARGETARCH" = amd64 ]; then \
      curl -sSfL --proto '=https' --retry 3 -o /tmp/sonarlint.vsix \
        "https://open-vsx.org/api/SonarSource/sonarlint-vscode/linux-x64/${SONARLINT}/file/SonarSource.sonarlint-vscode-${SONARLINT}@linux-x64.vsix" \
      && unzip -q /tmp/sonarlint.vsix -d /tmp/sonarlint \
      && mv /tmp/sonarlint/extension "/root/.vscode/extensions/sonarsource.sonarlint-vscode-${SONARLINT}-linux-x64" \
      && chmod -R u+rwX "/root/.vscode/extensions/sonarsource.sonarlint-vscode-${SONARLINT}-linux-x64/jre"; \
    else \
      curl -sSfL --proto '=https' --retry 3 -o /tmp/sonarlint.vsix \
        "https://open-vsx.org/api/SonarSource/sonarlint-vscode/${SONARLINT}/file/SonarSource.sonarlint-vscode-${SONARLINT}.vsix" \
      && unzip -q /tmp/sonarlint.vsix -d /tmp/sonarlint \
      && mv /tmp/sonarlint/extension "/root/.vscode/extensions/sonarsource.sonarlint-vscode-${SONARLINT}" \
      && mkdir -p "/root/.vscode/extensions/sonarsource.sonarlint-vscode-${SONARLINT}/jre" \
      && ln -s "$(dirname "$(dirname "$(readlink -f "$(command -v java)")")")" "/root/.vscode/extensions/sonarsource.sonarlint-vscode-${SONARLINT}/jre/system"; \
    fi \
 && rm -rf /tmp/sonarlint /tmp/sonarlint.vsix
# A container has no GPU: the window draws in software, through X.
ENV LIBGL_ALWAYS_SOFTWARE=1
# The pdflatex of TeX makes a LaTeX file into pages with its SyncTeX, and the pdftocairo of Poppler draws them.
RUN apt-get update \
 && apt-get install -y --no-install-recommends texlive-latex-base poppler-utils \
 && rm -rf /var/lib/apt/lists/*
# What the suites start beside the window, as the CI's job installs them. zstd is the reference that the remote suite
# checks its frames against. Node runs the script plugins, on a release of its 24 line that holds the fixes of its
# permission model. Pyright comes from npm. rustup brings the stable toolchain with rust-analyzer, which the server
# suites start in their boxes.
#
# Each of the two archives has the checksum that its publisher gives for the version, one for each processor. A new
# version needs its two checksums here.
ARG NODE=24.23.0
ARG NODE_AMD64=2fc22187ff0f84142061112bb34fa8e1f5161172f0735b8aa98ba45917fa2369
ARG NODE_ARM64=2887a787e600588c0bac69748f8544b5627aff1e6957634225e6f59940297d7b
ARG PYRIGHT=1.1.414
ARG RUSTUP=1.29.4
ARG RUSTUP_AMD64=dd881cd289f588cae10e098b675fe77e2dc66cba7246a2ef2381f33a0f363c13
ARG RUSTUP_ARM64=62688ed6e38d7331725d3d7d6029811188350be85d74f07f6edf22929a8a9125
RUN apt-get update \
 && apt-get install -y --no-install-recommends xz-utils zstd \
 && rm -rf /var/lib/apt/lists/* \
 && if [ "$TARGETARCH" = amd64 ]; then \
      machine=x64; node_sum="$NODE_AMD64"; rust=x86_64; rustup_sum="$RUSTUP_AMD64"; \
    else \
      machine=arm64; node_sum="$NODE_ARM64"; rust=aarch64; rustup_sum="$RUSTUP_ARM64"; \
    fi \
 && curl -sSfL --proto '=https' --retry 3 -o /tmp/node.tar.xz \
      "https://nodejs.org/dist/v${NODE}/node-v${NODE}-linux-${machine}.tar.xz" \
 && echo "${node_sum}  /tmp/node.tar.xz" | sha256sum -c - \
 && tar -xJf /tmp/node.tar.xz -C /usr/local --strip-components=1 \
 && npm install -g --ignore-scripts "pyright@${PYRIGHT}" \
 && curl -sSfL --proto '=https' --retry 3 -o /tmp/rustup-init \
      "https://static.rust-lang.org/rustup/archive/${RUSTUP}/${rust}-unknown-linux-gnu/rustup-init" \
 && echo "${rustup_sum}  /tmp/rustup-init" | sha256sum -c - \
 && chmod +x /tmp/rustup-init \
 && /tmp/rustup-init -y --profile default --component rust-analyzer \
 && rm /tmp/node.tar.xz /tmp/rustup-init
ENV PATH=/root/.cargo/bin:${PATH}
# The display displayed to a browser on this machine as the harness runs.
COPY watch.sh /usr/local/bin/orior-watch
RUN chmod +x /usr/local/bin/orior-watch
WORKDIR /ui

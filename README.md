# Tabvla

Tabvla is an IDE in C.

![The Edit view with a coherence file open, the bridge beside it and the terminal under it](ui/docs/img/window.png)

## The IDE

The IDE has two programs.

- **impero** ([`ui/cli/`](ui/cli)), the program `imp`, is a command-line IDE. It also runs behind the
  window. It holds all commands, all state and all memory. It runs on Windows, macOS, Linux and other
  POSIX systems, on x86-64 and on AArch64.
- **tabvla** ([`ui/gui/src/`](ui/gui/src)), the program `tab`, is the window. It is native C on each
  system: Win32 on Windows, X11 on Linux and AppKit on macOS. Each of its menu items runs an impero
  command.

The editor parses a file once, and parses it again only after the file changes.

## Build

impero and tabvla need Clang, and `llvm-rc` on Windows. On Linux the window talks to the X server
directly, with no X11 library. [The app page](ui/README.md#running-it) lists the parts of impero and
tabvla.

```sh
git clone --recurse-submodules https://github.com/dstroy0/tabvla.git && cd tabvla
ui/cli/build.sh                     # impero, into build/cli/<target>/
ui/cli/build.sh window              # tabvla, into build/cli/<target>/
```

The submodules are MMgr, embedded_types, export, base, window and tessera. On Windows, build impero and
tabvla in Git Bash.

The protocol of [LStar](https://github.com/dstroy0/LStar) is optional. The programs build and run without it. This
command adds it, and the next build shows its menu:

```sh
git submodule update --init --checkout deps/LStar
```

The tests are Unity unit tests for each module of impero, in
[`utils/test/ui/cli/src/`](utils/test/ui/cli/src).

## Documentation

| page | what it covers |
| --- | --- |
| [The app](docs/app.md) | the IDE window and its command line |

## Licensing

Tabvla is free to use under the AGPL, always. The commercial contract and the educator's license each bind the signer to each condition of use. [Licensing](docs/licensing.md) says which one governs a use.

**Author:** dstroy0 (Douglas Quigg) <dquigg123@gmail.com>

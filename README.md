# Tabvla

[![build](https://github.com/dstroy0/tabvla/actions/workflows/build.yml/badge.svg?branch=main)](https://github.com/dstroy0/tabvla/actions/workflows/build.yml)
[![bounds](https://github.com/dstroy0/tabvla/actions/workflows/bounds.yml/badge.svg?branch=main)](https://github.com/dstroy0/tabvla/actions/workflows/bounds.yml)
[![codeql](https://github.com/dstroy0/tabvla/actions/workflows/codeql.yml/badge.svg?branch=main)](https://github.com/dstroy0/tabvla/actions/workflows/codeql.yml)
[![docs](https://github.com/dstroy0/tabvla/actions/workflows/docs.yml/badge.svg?branch=main)](https://github.com/dstroy0/tabvla/actions/workflows/docs.yml)
[![sonarcloud](https://github.com/dstroy0/tabvla/actions/workflows/sonarcloud.yml/badge.svg?branch=main)](https://github.com/dstroy0/tabvla/actions/workflows/sonarcloud.yml)
[![quality gate](https://sonarcloud.io/api/project_badges/measure?project=dstroy0_tabvla&metric=alert_status)](https://sonarcloud.io/summary/overall?id=dstroy0_tabvla)

Tabvla is an IDE in C.

![The Edit view with a coherence file open, the bridge beside it and the terminal under it](docs/img/window.png)

## The IDE

The IDE has two programs.

- **impero** ([`src/cli/`](src/cli)), the program `imp`, is a command-line IDE. It also runs behind the
  window. It holds all commands, all state and all memory. It runs on Windows, macOS, Linux and other
  POSIX systems, on x86-64 and on AArch64.
- **tabvla** ([`src/gui/`](src/gui)), the program `tab`, is the window. It is native C on each
  system: Win32 on Windows, Wayland or X11 on Linux, and AppKit on macOS. Each of its menu items runs an
  impero command.

The editor parses a file once, and parses it again only after the file changes.

## One tree

The folder that you open is one tree, and each file is a branch of it. One walk reads each file as the folder opens. It
runs behind the window, and the branch keeps the declarations and the leaves of the file. A leaf is one token of the grammar, or the blanks between two.

- **A reader takes the leaves from the branch.** Usages, Rename, the callers of a function, the hints and completion do
  not color a file again. They take leaves only for the text that the walk read, and a hash of the text tells them. The
  editor colors a text with an edit that you did not save, as before.
- **The leaves are small.** Those of C source take half the bytes of the text. All leaves of a tree take 64 MiB at most,
  and a file past that keeps its declarations alone.
- **A long file does not delay the others.** A worker walks each file past 1 MiB by itself, and the names in it join
  the tree when it ends. The branch keeps the declarations of such a file, 2097152 of them and 32 MiB of names at most.
- **A long file gets its color on more than one core.** The worker cuts the file into parts of 64 KiB and colors up to
  16 of them at the same time. The setting `cores-reserved` tells how many cores stay free for you. A part that starts
  inside a long comment can get its color two times, as the worker learns that from the part before it.
- **A search reads a long file a part at a time.** A part ends between two statements at the top of the file, and thus a
  function and its locals stay together. References and Rename read a file of any size that way, from the disk or from
  an open text with its edits.
- **A search colors no part that the walk colored.** The walk of a long file puts the leaves of its parts into a file
  under `leaves` in the folder of tabvla. That file takes about half the bytes of the text, and it goes when tabvla
  closes. A search waits for a walk that goes on and takes its leaves. A hash of the text tells a part that changed
  since, and the search colors that part alone.
- **A search names what it could not read.** That is a file with the name and a function of more than 524,288 leaves, or
  a line of more than 524,288 characters. References names the file, and Rename then writes nothing.
- **A rename writes each file or none.** The uses of a file go into its view as one step for each 4,096 of them. Where a
  file refuses the write, tabvla puts the old name back into the files before it. A tab that was open gets its text back
  by undo, and it shows no change. The message names the file that refused.
- **An edit of a long file joins its branch at once.** The walk marks a line about every 64 KiB, with the state of the
  grammar there. An edit moves the marks and the names after it by its count of lines. The worker then colors from the
  mark before the edit to the first mark with the state that it had.
- **A long file that grows has its new lines walked alone.** The last mark is at the end of the text. A line that
  another program puts there costs the walk of that line, for a log and for source of any size.
- **A save of a long file walks nothing.** Its branch has every edit already, and it takes the stamp of the new file.
  A close with no save drops the edits, and the worker then walks the file again.
- **A file with no symbols has a row in Problems.** The row tells that the disk did not give the file, or that the
  memory had no room for its names. The row goes as the walk reads the file, and as the file goes.
- **The errors of a deleted file go from Problems.** A file that is still open keeps them until it closes.
- **One limit remains.** The walk leaves out a file whose language names no declaration.

## Long files

A file has no limit on its size. impero opens a file past 1 MiB in pages, and never holds such a file whole. It
reads the lines near the view from the disk. The walk of the tree makes an index of the lines as it reads the file, and
the open takes that index. A file that no walk read gets its index on a thread of its own. The text is there before
that index ends.

- **The text is a list of pieces.** Each piece is a run of lines in the file, or a run of lines in the shadow. The
  shadow is a file beside yours, with the name `.<file>.~`. An edit writes its lines there and changes the list.
- **Your file changes only at a save.** A worker writes a new file from the pieces, and that file then takes the
  place of yours. You can edit while the save runs.
- **A save copies the ranges that you did not change.** It does not look at their lines. The index of the new file is
  the old one, moved by an offset for each piece. A file with two kinds of line ends goes over a line at a time.
- **Local History keeps no copy of a file.** A save stores the bytes that it took out, and their places. An older text
  comes from the file on the disk and those bytes. Where another program changes the file, its history starts again.
- **The history of a save takes a fixed room in memory.** Each of its calls has one cell of 512 KiB, for a file of any
  size and for any count of changes. The lists are files, and a call reads them a window at a time.
- **Undo reads the shadow.** A long text of an undo step stays in the shadow and takes no memory. The steps stay
  through a save. The shadow goes when you close the file, and until then it only grows.
- **A long copy, cut or delete goes on at once.** A worker takes the text as it was, for the clipboard and for undo.
  For undo, text that the shadow has already stays where it is, and only lines of your file go there. If the disk is
  full, auto save waits and undo tries again.
- **Find searches on a worker.** The first matches show while it goes on. A key for the next match, or a replace, waits
  for its match and not for the window.
  Find sifts the bytes of the file, and decodes only the lines with a hit.
- **Indent, comment and a change of case have no limit.** A worker writes the changed lines into the shadow, and they go
  in as one step of undo. An edit inside those lines stops the change, and your edit stays.
  Undo stops a change or a paste that goes on.
- **Sort Lines and Delete Duplicate Lines have no limit.** Workers sort the text in parts of 8 MiB, and each part goes
  into the shadow. A merge then reads the parts a window at a time.
- **A paste has no limit at one cursor.** Past 8 MiB, a worker puts the text into the shadow while you edit and save.
  The status bar shows how much came, and Esc stops it. The text goes in where you pasted it, as one step of undo. If
  the other program stops before the end, no part of the text stays.

A short file moves into pages when an edit takes it past 1 MiB. It does so too when another program
makes it that long, unless the text has edits not saved. These limits remain:

- One line takes 16 MiB at most.
- A paste at more than one cursor takes 64 MiB at most.
- An indent, or another change of the selected lines, takes 65 MiB at most for its old and new text together.

## Build

impero and tabvla need Clang, and `llvm-rc` on Windows. On Linux the window talks to the Wayland
compositor or the X server directly, with no library of either. Where an X server answers, XWayland
too, it takes X11, as its own pointer then stays on through a drag, as on Windows. It takes Wayland
where no X server answers, or where a monitor has a scale over 1. [The app page](docs/development/README.md#running-it) lists the parts of impero and
tabvla.

```sh
git clone --recurse-submodules https://github.com/dstroy0/tabvla.git && cd tabvla
scripts/build.sh                     # impero, into build/cli/<target>/
scripts/build.sh window              # tabvla, into build/cli/<target>/
```

The submodules are MMgr, embedded_types, export, base, window and tessera. On Windows, build impero and
tabvla in Git Bash.

The protocol of [LStar](https://github.com/dstroy0/LStar) is optional. The programs build and run without it. This
command adds it, and the next build shows its menu:

```sh
git submodule update --init --checkout deps/LStar
```

The tests are Unity unit tests for each module of impero, in
[`test/unit/cli/`](test/unit/cli).

## Documentation

| page | what it covers |
| --- | --- |
| [The app](docs/app.md) | the IDE window and its command line |

## Licensing

Tabvla is free to use under the AGPL, always. The commercial contract and the educator's license each bind the signer to each condition of use. [Licensing](docs/licensing.md) says which one governs a use.

**Author:** dstroy0 (Douglas Quigg) <dquigg123@gmail.com>

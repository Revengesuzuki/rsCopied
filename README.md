# rsCopied

Somebody pasted zlib into your project years ago. rsCopied tells you which zlib it was and which lines have been edited since.

```console
$ rscopied engine
thirdparty/zlib: zlib 1.2.11 (2017-01-15)
  26 files: 25 as upstream, 1 changed
  7 later releases, latest 1.4 (2026-11-04)
  thirdparty/zlib/inflate.c: changed, compared with 1.2.11
    191: added  if (windowBits > 0 && windowBits < 9) windowBits = 9;
    upstream: https://github.com/madler/zlib/blob/v1.2.11/inflate.c
26 C/C++ files looked at, 1 library copy found, 1 changed file. Known: 17 libraries, data from 2026-12-25.
```

That patch is the thing you lose when you update the folder. It also explains why a version number alone says little: a copy can call itself 1.2.11 and carry a later fix, or call itself current and carry an old one.

> [!NOTE]
> This is early work. There is no release yet, so you have to build the library data yourself.

## How a file is judged

The code is cut into statements, without comments and layout. Those are compared with every version of the file in the library's public history, released or not.

| Result | Meaning |
|---|---|
| as upstream | The code and the comments are upstream's. Blank space may differ. |
| with other comments | The code is upstream's, the comments are not. |
| changed | At least 70% of the statements are upstream's, but no upstream version is the same. Every edit is listed. |
| holds library code | Too different to list edits, for example a library pasted into a bigger file. Shown with `--all`. |

Running a formatter over the copy, changing its line ends or renaming `.c` to `.cpp` does not count as a change. Code from a commit that never became a release does not either; the commit is named instead. An edit that upstream also made later is marked, but it is still an edit.

rsCopied does not say whether a copy is vulnerable. It has no list of security problems.

## Libraries it knows

cJSON, Dear ImGui, LodePNG, Lua (5.1 and later), lz4, miniz, nlohmann/json, pugixml, SQLite (the single-file download, 3.7.16 and later), stb, stb_image_resize, stb_sprintf, tinyxml2, xxHash, zlib, zlib-ng and zstd.

A copy of anything else is not reported at all. "No library copy found" means none of these.

## Build

You need CMake 3.20 and a C++20 compiler. The tests pass on Ubuntu 24.04 (GCC 13 and Clang 18), Windows Server 2025 and macOS 15. The complete library data and real projects have only been tried on Ubuntu.

```sh
cmake -B build
cmake --build build
```

The library data is made from the original repositories and downloads. This needs `git` and `curl`, fetches more than a gigabyte the first time and took about five minutes after that:

```sh
build/rscopied-build --recipes data/libraries.txt --cache cache --out build/rscopied.dat
```

After that rsCopied works without a network connection.

## Use

```
rscopied [--data FILE] [--json] [--all] [folder]
```

| Exit code | |
|---|---|
| 0 | no changed copy |
| 1 | at least one copy was changed |
| 2 | something could not be checked, or the program could not run |

If a copy was changed and another file could not be read, the exit code is 1 and the file is listed as not checked.

## Adding a library

Libraries are described in [`data/libraries.txt`](data/libraries.txt): where the history is, which files matter and where the version is written. The top of the file explains the lines. `rscopied-build --only NAME` builds the data for one of them.

## License

GPL-3.0-or-later. See [LICENSE](LICENSE) and [NOTICE](NOTICE), which keeps the author's name and the project link with every copy. The library data holds hashes, not source text.

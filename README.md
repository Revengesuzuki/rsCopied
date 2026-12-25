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
26 C/C++ files looked at, 1 library copy found, 1 changed file. Known: 63 libraries, data from 2026-12-25.
```

Update that folder without knowing about line 191 and the patch is gone. The version number in the header does not help: a copy that calls itself 1.2.11 may already have a later fix.

## How a file is judged

The code is cut into statements, without comments and layout. Those are compared with every version of the file in the library's public history, released or not.

| Result | Meaning |
|---|---|
| as upstream | The code and the comments are upstream's. Blank space may differ. |
| with other comments | The code is upstream's, the comments are not. |
| made from a template | Upstream ships the file as `.in` and the build fills in the blanks. |
| changed | At least 70% of the statements are upstream's, but no upstream version is the same. Every edit is listed. |
| holds library code | Too different to list edits, for example a library pasted into a bigger file. Shown with `--all`. |

Running a formatter over the copy, changing its line ends or renaming `.c` to `.cpp` does not count as a change. Code from a commit that never became a release does not either; its date and commit are named instead. An edit that upstream also made later is marked, but it is still an edit.

rsCopied does not say whether a copy is vulnerable. It has no list of security problems.

## Libraries it knows

| Used for | Libraries |
|---|---|
| Compression | Brotli, bzip2, lz4, miniz, Snappy, zlib, zlib-ng, zstd, and Chromium's version of zlib |
| Images and fonts | FreeType, libjpeg-turbo, libpng, libwebp, LodePNG, nanosvg, stb_image_resize, tinyexr |
| Sound | dr_libs, miniaudio, minimp3 |
| Text and data | cJSON, Expat, fast_float, fmt, jsmn, JsonCpp, nlohmann/json, pugixml, RapidJSON, simdjson, stb_sprintf, tinyxml2, toml++, utfcpp, yaml-cpp |
| Settings and command lines | CLI11, cxxopts, inih, linenoise |
| Tests and logs | Catch2, doctest, GoogleTest, spdlog |
| 3D and interface | cgltf, Dear ImGui, earcut.hpp, GLM, meshoptimizer, Nuklear, sokol, tinyobjloader |
| Other | BLAKE3, cpp-httplib, Hedley, hiredis, http-parser, Lua, magic_enum, SQLite, stb, uthash, xxHash, and the Linux kernel's version of xxHash |

`rscopied --list` prints them with the newest version in your data. A copy of anything else is not reported at all, so "no library copy found" means none of these.

It misses SQLite older than 3.5.2 and SQLite's separate source files. It knows the single-file download.

If a library and your project both took a file from a third place, the library is named as the source.

Edits are found by statement. A change inside a comment is not listed, and a long macro counts as one statement.

## In GitHub Actions

```yaml
- uses: actions/checkout@v6
- uses: Revengesuzuki/rsCopied@v0.3.0
  with:
    path: .
```

The step fails if a copy was changed, marks the first edit in every changed file and writes a table to the summary page. It runs on GitHub's macOS, x64 Linux and x64 Windows machines.

## On your computer

Each [release](https://github.com/Revengesuzuki/rsCopied/releases) has a package for macOS, x64 Linux and x64 Windows with the program and the library data in it. Unpack it and run `rscopied` on a folder. It does not use the network.

The macOS program runs on Apple silicon and Intel. It is not notarized by Apple, so macOS may refuse to open it if you downloaded it with a browser.

```
rscopied [--data FILE] [--all] [--json | --github | --accept | --list] [folder]
```

| Exit code | |
|---|---|
| 0 | no changed copy, or all changes are accepted |
| 1 | at least one copy was changed |
| 2 | something could not be checked, or the program could not run |

If a copy was changed and another file could not be read, the exit code is 1 and the file is listed as not checked.

## Edits you want to keep

`rscopied --accept` writes every changed file to `rscopied.accept` in the scanned folder. Commit it, and those edits stop failing the check:

```
# needed by our old save files
48923734dbcad374 thirdparty/zlib/inflate.c
```

The first part is a hash of the code. If someone edits `inflate.c` again, it no longer fits and the file is reported again. Notes that start with `#` are yours; running `--accept` once more keeps them.

## Build it yourself

You need CMake 3.20 and a C++20 compiler. The tests pass on Ubuntu 24.04 (GCC 13 and Clang 18), Windows Server 2025 and macOS 15.

```sh
cmake -B build
cmake --build build
```

Put `rscopied.dat` from a release next to the program, or make it from the original repositories and downloads. That needs `git` and `curl`, fetches about three gigabytes the first time and has only been tried on Ubuntu:

```sh
build/rscopied-build --recipes data/libraries.txt --cache cache --out build/rscopied.dat
```

## Adding a library

Libraries are described in [`data/libraries.txt`](data/libraries.txt): where the history is, which files matter and where the version is written. The top of the file explains the lines. `rscopied-build --only NAME` builds the data for one of them. [`docs/NOTES.md`](docs/NOTES.md) says how the findings are checked and what is still missing.

## License

GPL-3.0-or-later. See [LICENSE](LICENSE) and [NOTICE](NOTICE), which keeps the author's name and the project link with every copy. The library data holds hashes, not source text.

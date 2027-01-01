<picture><source media="(prefers-color-scheme: light)" srcset="docs/images/art/banner-light.webp"><img width="100%" src="docs/images/art/banner-dark.webp" alt="rsCopied. A butterfly with one spot replaced by a sewn-on patch."></picture>

Somebody pasted zlib into your project years ago. rsCopied tells you which zlib it was and which lines have been edited since. It knows zlib and 120 other libraries that people paste into C and C++ projects, and the edited copies of them in 34 bigger projects such as LVGL and CPython.

```console
$ rscopied engine
thirdparty/zlib: zlib 1.2.11 (2017-01-15)
  26 files: 25 as upstream, 1 changed
  7 later releases, latest 1.4 (2026-11-04)
  thirdparty/zlib/inflate.c: changed, compared with 1.2.11
    191: added  if (windowBits > 0 && windowBits < 9) windowBits = 9;
    upstream: https://github.com/madler/zlib/blob/v1.2.11/inflate.c
26 C/C++ files looked at, 1 library copy found, 1 changed file.
Known: 121 libraries and the edited copies in 34 projects, data from 2027-01-01.
```

Update that folder without knowing about line 191 and the patch is gone. rsCopied can [take it along](#take-your-edits-to-a-later-release). The version number in the header does not help: a copy that calls itself 1.2.11 may already have a later fix.

<picture><source media="(prefers-color-scheme: light)" srcset="docs/images/art/how-light.webp"><img width="100%" src="docs/images/art/how-dark.webp" alt="Three steps. Somebody pasted a library in years ago. rsCopied compares it with the original releases. You get the version and the edited lines."></picture>

## Try it

<picture><source media="(prefers-color-scheme: light)" srcset="docs/images/art/install-light.webp"><img align="right" width="110" src="docs/images/art/install-dark.webp" alt=""></picture>

Each [release](https://github.com/Revengesuzuki/rsCopied/releases) has a package for macOS, x64 Linux and x64 Windows. It holds the program and the library data, so there is nothing to install:

```sh
tar xzf rscopied-3.1.0-linux-x64.tar.gz
rscopied-3.1.0/rscopied path/to/your/project
```

On Windows, unpack the zip file and run `rscopied.exe` the same way. The program reads the C and C++ files in the folder, changes none of them and does not use the network.

The macOS program runs on Apple silicon and Intel. It is not notarized by Apple, so macOS may refuse to open it if you downloaded it with a browser.

<picture><source media="(prefers-color-scheme: light)" srcset="docs/images/art/divider-light.webp"><img width="100%" src="docs/images/art/divider-dark.webp" alt=""></picture>

## How a file is judged

The code is cut into statements, without comments and layout. Those are compared with every version of the file in the library's public history, released or not.

| Result | Meaning |
|---|---|
| as upstream | The code and the comments are upstream's. Blank space may differ. |
| with other comments | The code is upstream's, the comments are not. |
| made by the build | Upstream's build made it from an `.in` file, with a generator or in its configure step, so copies differ. |
| changed | At least 70% of the statements are upstream's, but no upstream version is the same. Every edit is listed. |
| too old, too new | The file states a version from before the first known one or after the last. What is different about it may be upstream's own work, so it is not compared. |
| holds library code | Too different to list edits, for example a library pasted into a bigger file. Shown with `--all`. |

Running a formatter over the copy, cutting a long string in two, changing its line ends or renaming `.c` to `.cpp` does not count as a change, and neither does what CVS or Subversion filled into a line like `$Id$`. Code from a commit that never became a release does not either; its date and commit are named instead. An edit that upstream also made later is marked, but it is still an edit.

Some histories start late. Arm's public ones begin with CMSIS 4.3, while many projects still have version 1.30 from 2009:

```console
$ rscopied firmware
cmsis: CMSIS-Core older than 4.3.0
  1 file: 0 as upstream, 1 too old to compare
  21 later releases, latest 6.4.0 (2026-10-08)
  cmsis/core_cm3.h: states version 1.30, older than any known (4.10)
1 C/C++ file looked at, 1 library copy found, 0 changed files, 1 too old to compare.
Known: 121 libraries and the edited copies in 34 projects, data from 2027-01-01.
```

A few old versions of utfcpp, stb_image and stb_truetype that their authors no longer offer were taken from copies in other projects. They are in `data/old`, and [docs/NOTES.md](docs/NOTES.md) says how they were checked.

## Take your edits to a later release

Download the release your copy comes from and the one you want, and unpack both. rsCopied puts your edits into the new one:

```console
$ rscopied --old zlib-1.2.11 --new zlib-1.3.1 --out merged engine
thirdparty/zlib: zlib 1.2.11 (2017-01-15), to go to 1.3.1
  25 files without edits, as in 1.3.1
  thirdparty/zlib/inflate.c: 1 edit
    174: carried over  if (windowBits > 0 && windowBits < 9) windowBits = 9;
26 files written to merged: 1 edit carried over, no conflict.
A merge without a conflict can still be wrong. Build it and run your tests.
```

The result goes to a new folder and nowhere else. Copy it over your project when you are happy with it, then build and run your tests.

Each edited file is merged by lines from three sides: the old release, your copy and the new release. If upstream changed the same lines, both versions are in the file between the marks that Git uses, and the exit code is 1. zlib 1.4 has such a conflict with the edit above. An edit that upstream has made too is named and not made twice. In C and C++ files, but not in Makefiles, a formatter's work is no edit, as long as it only moved blanks and line ends; the result looks like upstream's file then.

rsCopied checks first that the old folder is the release your copy comes from, and stops if it is not. A file that comes from another release than the rest is left to you, because the merge could undo a fix in it. So are edited files that the new release does not have any more, files that are no text and edited files with the line ends of old Macs (a carriage return only). All of them are listed, together with files that upstream moved or added and files that only you have.

If the folder holds more than one copy of the library, give the folder of one of them. If rsCopied is stopped in the middle, `merged.part` is left over and can be deleted.

## In GitHub Actions

<picture><source media="(prefers-color-scheme: light)" srcset="docs/images/art/action-light.webp"><img align="right" width="110" src="docs/images/art/action-dark.webp" alt=""></picture>

```yaml
- uses: actions/checkout@v6
- uses: Revengesuzuki/rsCopied@v3.1.0
  with:
    path: .
```

The step fails if a copy was changed, marks the first edit in every changed file and writes a table to the summary page. It runs on GitHub's macOS, x64 Linux and x64 Windows machines. For that it downloads the package of its own version from this repository with `gh`, compares the SHA-256 and unpacks it in the folder for temporary files. It changes nothing in your project or in the home folder.

`also: tools/kit.dat` adds [libraries of your own](#libraries-it-does-not-know), one file in each line.

## Edits you want to keep

`rscopied --accept` writes every changed file to `rscopied.accept` in the scanned folder. Commit it, and those edits stop failing the check:

```
# needed by our old save files
48923734dbcad374 thirdparty/zlib/inflate.c
```

The first part is a hash of the code. If someone edits `inflate.c` again, it no longer fits and the file is reported again. Notes that start with `#` are yours; running `--accept` once more keeps them. This list is the only file that rsCopied ever writes in your project. If it is stopped in the middle, the old list is still whole, and `rscopied.accept.new` may be left over. Delete that before the next `--accept`.

## Options

<picture><source media="(prefers-color-scheme: light)" srcset="docs/images/art/use-light.webp"><img align="right" width="110" src="docs/images/art/use-dark.webp" alt=""></picture>

```
rscopied [--also FILE]... [--all] [--json | --github | --accept | --list] [folder]
rscopied [--also FILE]... [--all] --old DIR --new DIR --out DIR [folder]
rscopied --learn NAME --out FILE DIR...
```

`--all` lists unchanged files too, `--json` prints everything for another program, and `rscopied --help` explains the rest.

| Exit code | |
|---|---|
| 0 | no changed copy, or all changes are accepted |
| 1 | at least one copy was changed |
| 2 | something could not be checked, or the program could not run |

With `--out`, 0 means that every edit is in the result, 1 that there are conflicts or files left to you, and 2 that nothing was written or something could not be checked.

If a copy was changed and another file could not be read, the exit code is 1 and the file is listed as not checked.

<picture><source media="(prefers-color-scheme: light)" srcset="docs/images/art/divider-light.webp"><img width="100%" src="docs/images/art/divider-dark.webp" alt=""></picture>

## Libraries it knows

| Used for | Libraries |
|---|---|
| Compression | Brotli, bzip2, FiniteStateEntropy, lz4, LZMA SDK, miniz, minizip-ng, Snappy, zlib, zlib-ng, zstd, and the versions of zlib from Chromium, Cloudflare and Intel |
| Images and fonts | FreeType, libjpeg-turbo, libpng, libwebp, LodePNG, nanosvg, stb_image_resize, tinyexr, and FLTK's version of nanosvg |
| Sound | dr_libs, KISS FFT, miniaudio, minimp3, and Codec 2's version of KISS FFT |
| Text and data | ArduinoJson, cJSON, dtoa-benchmark, Expat, fast_float, fmt, Jansson, jsmn, JsonCpp, Nanopb, nlohmann/json, Parson, PicoJSON, pugixml, RapidJSON, simdjson, stb_sprintf, tinyformat, tinyxml2, toml++, utfcpp, yaml-cpp, yyjson |
| Settings and command lines | CLI11, cxxopts, inih, linenoise |
| Tests and logs | Catch2, doctest, Easylogging++, GoogleTest, log.c, munit, Nonius, spdlog, Unity Test |
| Hardware and networks | CMSIS-Core, cpp-httplib, ENet, FreeRTOS, HIDAPI, http-parser, lwIP, Mongoose, ppp, SDL's version of HIDAPI, and BadVPN's version of lwIP |
| Math and geometry | earcut.hpp, Eigen, GLM, MikkTSpace, nanoflann, poly2tri, and Blender's version of MikkTSpace |
| 3D and interface | cgltf, Dear ImGui, GLFW, ImGuizmo, ImPlot, meshoptimizer, Nuklear, sokol, tinygltf, tinyobjloader |
| Hashes and ciphers | BLAKE3, Monocypher, MurmurHash, tiny-AES-c, xxHash, and the Linux kernel's version of xxHash |
| Other | concurrentqueue, dirent, Hedley, hiredis, klib, Lemon, Lua, LuaJIT, magic_enum, MinHook, pybind11, readerwriterqueue, sds, SQLite, stb, TinyCThread, TLSF, uthash, the versions of klib from BWA, HTSlib and minimap2, Espressif's version of TLSF, and OpenResty's version of LuaJIT |
| Edited copies of these | Apple's Expat, Assimp, CPython, DCMTK, DeSmuME, EDK II, ESP-IDF, ESP8266 SDK, esp-tflite-micro, GZDoom, JUCE, Linux, LLVM, LVGL, Mbed OS, MCUXpresso SDK, Mesa, Node, NodeMCU, p7zip, PHP, PlatformIO's Unity Test, PlutoVG, POCO, RetroArch, scikit-learn, SDL_image, SpeexDSP, SQLite3 Multiple Ciphers, StormLib, U-Boot, wxSQLite3, wxWidgets, ZipArchive |

The last row is for copies that did not come from the library itself. LVGL, for example, has edited LodePNG and Expat, so a file from there is LVGL's and not a changed Expat. Only the files that these projects changed are known.

`rscopied --list` prints them with the newest version in your data. A copy of anything else is not reported at all, so "no library copy found" means none of these. [Other libraries](#libraries-it-does-not-know) can be added.

SQLite is known as the single-file download since 3.5.2 and as separate source files since the beginning. Its generated files are known from 3.5.2 on, and from 2.8.17.

## Libraries it does not know

You can teach rsCopied a library, one of your company's own for example. Unpack its releases, each into a folder with the version in its name:

```console
$ rscopied --learn game-music-emu --out gme.dat gme-0.6.4 gme-0.6.5 gme-0.6.6
game-music-emu: 3 releases, 0.6.4 to 0.6.6
  143 files in 247 versions
  no macro with the version found, so copies older or newer than these releases are called changed
gme.dat written, 163 KB. Use it with --also gme.dat.
```

From then on it finds pasted copies of that library too, with their version and their edits:

```console
$ rscopied --also gme.dat player
thirdparty/gme: game-music-emu 0.6.5
  114 files: 113 as upstream, 1 changed
  1 later release, latest 0.6.6
  thirdparty/gme/gme.cpp: changed, compared with 0.6.5
    146: added  if ( size > 64000000 ) return "File too big";
    upstream: gme-0.6.5/gme/gme.cpp
114 C/C++ files looked at, 1 library copy found, 1 changed file.
Known: 121 libraries and the edited copies in 34 projects, data from 2027-01-01, and 1 library of your own.
```

`--also` works with everything else: `--json`, `--accept`, `--list`, and `--old` and `--new` to [take the edits along](#take-your-edits-to-a-later-release). You can give it more than once. The data file holds hashes, names of files and folders, macro names and version numbers, but no source text. The releases are only read.

- Only the releases you give it are known. A copy of something between two of them is called changed.
- If a macro such as `KIT_VERSION` states the version, rsCopied finds it and can tell that a copy is older or newer than your releases. With days as versions, such as 2026-01-31, it cannot tell that a copy is newer.
- 1.2-rc1, 1.2-beta and the like come before 1.2.
- What a release holds unchanged from one of the libraries below is left out. If your library took code from anywhere else, a copy of that code is taken for your library.
- Keep the releases. A later rsCopied may need the data file made again, and says so then.
- A data file from somebody else is only as good as the person who made it. A damaged one is refused.

## What it does not see

<picture><source media="(prefers-color-scheme: light)" srcset="docs/images/art/limits-light.webp"><img align="right" width="110" src="docs/images/art/limits-dark.webp" alt=""></picture>

If a library and your project both took a file from a third place, the library is named as the source.

Edits are found by statement. A change inside a comment is not listed, and a long macro counts as one statement. A formatter that sorts `#include` or `using` lines changes their order, and that is listed.

Links in the folder are not followed.

A merge without a conflict can still be wrong, for example if upstream renamed something that your edit uses. rsCopied does not compile anything. A formatter that also adds brackets around single statements makes real changes, so nearly every `if` is an edit then.

Your own edits are not found in a file that was made from an `.in` file or by a generator or that holds build settings, such as `jconfig.h`, nor in one that is too old or too new to compare. Such files do not fail the check. In GitHub Actions the second kind gets a warning.

A changed file that has fewer than ten telling statements in common with a library is only reported next to another file of that library. A class of six lines or a table of numbers looks the same everywhere.

The library data is as old as the release it came with. Of later versions rsCopied only knows what the copy itself says.

rsCopied does not say whether a copy is vulnerable. It has no list of security problems.

## Build it yourself

You need CMake 3.20 and a C++20 compiler. The tests pass on Ubuntu 24.04 (GCC 13 and Clang 18), Windows Server 2025 and macOS 15.

```sh
cmake -B build
cmake --build build
```

Put `rscopied.dat` from a release next to the program, or make it from the original repositories and downloads. That needs `git` and `curl`, fetches about four gigabytes the first time, keeps seven on disk and has only been tried on Ubuntu:

```sh
build/rscopied-build --recipes data/libraries.txt --cache cache --out build/rscopied.dat
```

## Adding a library

Libraries are described in [`data/libraries.txt`](data/libraries.txt): where the history is, which files matter and where the version is written. The top of the file explains the lines. `rscopied-build --only NAME` builds the data for one of them. [`docs/NOTES.md`](docs/NOTES.md) says how the findings are checked and what is still missing, and [`CHANGELOG.md`](CHANGELOG.md) what each version changed.

## License

<picture><source media="(prefers-color-scheme: light)" srcset="docs/images/art/license-light.webp"><img align="right" width="110" src="docs/images/art/license-dark.webp" alt=""></picture>

GPL-3.0-or-later. See [LICENSE](LICENSE) and [NOTICE](NOTICE), which keeps the author's name and the project link with every copy. The library data holds hashes, not source text. The files in `data/old` keep the licenses of their authors.

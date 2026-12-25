# Working notes

State on 25 December 2026, after 0.3.0. Findings in other people's projects are left out on purpose: they are not written down in this repository.

## Where things stand

- 0.1.0, 0.2.0 and 0.3.0 are published as pre-releases. 0.3.0 knows 63 libraries and has packages for macOS, x64 Linux and x64 Windows.
- The Action was tried on all three systems from `main`, with a clean copy, an edited copy and an accepted edit.
- 0.3.0 was measured on 170 projects, 331,123 C and C++ files. The published Linux package gave the same results as the local build.

| Set | How it was chosen | Files | As upstream | Other comments | Changed | From a template | Holds library code |
|---|---|---:|---:|---:|---:|---:|---:|
| 1 | 55 well-known projects | 138,865 | 4,202 | 82 | 362 | 1 | 74 |
| 2 | 55 others | 170,113 | 2,834 | 24 | 305 | 3 | 95 |
| 3 | 60, by the rule in `tools/pick.py` | 22,145 | 339 | 6 | 15 | 0 | 8 |

In set 3, two of the 15 changed files were wrong before the fixes in 0.3.0. One shared a table of numbers with a library, the other was compared with an old file because the recipe left out a folder.

## Next: 0.4.0

1. SQLite's separate source files. Only the single-file download is known. The official Git mirror has the history, but some files are generated during the build, so check which ones people paste.
2. Measure on the next 60 projects of `tools/pick.py`. Look at every changed and partial file. Show a false alarm in `tests/test.cpp` first, then fix it.
3. Add libraries that were pasted into several of those projects and are not known yet.
4. Run `tools/verify.py` and `tools/tags.py`, then release.

Dates: development until 20 January 2027, only checks and bug fixes from 21 January, last version on 23 January, end on 25 January.

## Known gaps

- SQLite before 3.5.2 has no single-file download. 3.6.16.1, 3.9.3, 3.12.0, 3.12.1, 3.18.1 and 3.18.2 have no archive either.
- If a library and a project both took a file from a third place, the library is named as the source. Seen with number formatting code and with CRC code for POWER.
- A library rewritten in another style, such as Lua 3.1 turned into C++, is mostly "holds library code".
- The macOS program is not notarized.
- A formatter that breaks a macro over several lines adds backslashes, so such a file is "with other comments" even if the comments are the same.
- Upstream's tests and examples are mostly left out of the recipes, so edits in them are not seen.

## Decisions

- The data holds hashes and no source text. A unit is a statement, a long comma list or a preprocessor directive, without comments and blanks.
- A file counts as a changed copy from 70% shared units. Below that it "holds library code" and is shown only with `--all`.
- Rows made only of numbers are evidence only if the file name fits. Unrelated projects share key tables and CRC constants.
- A fork gets near matches only when the original does not fit better. The kernel's xxHash, Chromium's zlib and zlib-ng are entries of their own.
- Some tags are wrong upstream. libpng's `v1.6.20` holds pngcrush, and there never was a libpng 1.5.3. `tools/tags.py` finds such tags.
- Release dates that are only the day of an import into Git are left out (`import-day`, `dates-from`).
- "Latest" follows the newest numbering scheme. lz4's r131 is older than 1.12.0.
- Exit code 1 means a changed copy, 2 means something was not checked. If both are true, it is 1.
- rsCopied makes no claim about vulnerabilities.

## Checking findings

The scripts in `tools/` need Python 3, git and GCC. They are not part of the program and share no code with it.

```sh
build/rscopied-build --recipes data/libraries.txt --cache cache --out build/rscopied.dat
python3 tools/pick.py projects                                # needs gh, about 10 minutes of searching
python3 tools/measure.py run build/rscopied projects results
python3 tools/measure.py show projects results
python3 tools/verify.py cache projects results
python3 tools/tags.py cache
```

`tools/measured.txt` holds hashes of the projects used so far. `pick.py` skips them; add the hashes it prints when a set is done.

## Making a release

1. Branch `next` from `main`, open a pull request, merge it, delete the branch. The tests run on Linux when `main` changes. Windows and macOS are started by hand.
2. Raise the version in `CMakeLists.txt`, `action.yml` and the example in `README.md`. They must match the tag.
3. Make a draft pre-release with the new tag, then run the `release` workflow once. It takes about 11 minutes, most of them for the library data. `data_from` reuses the data of an older release.
4. Download the packages, check `SHA256SUMS`, run one on the measured projects and compare with `measure.py compare`. Then publish.
5. Run `try the action` once for each system that is affected.

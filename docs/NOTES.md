# Working notes

State on 26 December 2026, after 0.4.0. Findings in other people's projects are left out on purpose: they are not written down in this repository.

## Where things stand

- 0.1.0 to 0.4.0 are published as pre-releases. 0.4.0 knows 98 libraries and has packages for macOS, x64 Linux and x64 Windows.
- The Action was tried on all three systems with 0.3.0 and on Linux with 0.4.0, with a clean copy, an edited copy and an accepted edit.
- The published Linux package of 0.4.0 gave the same results on set 4 as the local build.
- 0.3.0 was measured on sets 1 to 3. 0.4.0 was measured on set 4 and, to look for new false alarms, once more on 96 of the 170 older projects.

| Set | How it was chosen | Files | As upstream | Other comments | Changed | Made by the build | Holds library code |
|---|---|---:|---:|---:|---:|---:|---:|
| 1 | 55 well-known projects | 138,865 | 4,202 | 82 | 362 | 1 | 74 |
| 2 | 55 others | 170,113 | 2,834 | 24 | 305 | 3 | 95 |
| 3 | 60, by the rule in `tools/pick.py` | 22,145 | 339 | 6 | 15 | 0 | 8 |
| 4 | the next 60 by that rule | 15,292 | 853 | 2 | 81 | 0 | 4 |

Sets 1 to 3 were counted with 63 libraries, set 4 with 98. `tools/verify.py` finds nothing wrong in set 4 and in the 96 older projects.

What was wrong before 0.4.0, or would have been:

- zlib's configure step edits `zconf.h`, and so do some other builds. GitHub's code search has about 3,200 such headers among 45,000. They were called changed (`configure`).
- A generated file such as SQLite's `parse.c` differs with every build (`built`).
- lwIP and Mongoose contain public digest code. Projects with the same code seemed to hold lwIP or Mongoose, and a copied `tinydir.h` seemed to be an edited lwIP (`borrowed`).
- The recipe for Eigen left out its `bench` folder, which has its own `blas.h`.

## Which libraries were added

In set 4 no unknown library came up in two projects, apart from getopt, which has many origins. So the names came from GitHub's code search: how often a file like `kiss_fft.c` exists. For each new library, 25 random copies of one to three files were compared. Two were dropped again because their Git history starts too late and older originals looked changed: tronkko's dirent (1.13 is common and not in it) and MikkTSpace (starts in 2020).

Also left out: CMSIS (nothing public before 4.3, but many copies of 1.x and 3.x), FatFs (its site refused downloads here), the Khronos headers (generated, history starts in 2016).

## Next: 0.5.0

1. Measure on the next 60 projects of `tools/pick.py`, look at every changed and partial file, fix false alarms with a test first.
2. An older version than the first one known is called changed. The file often states its version, so it could say "older than what is known" instead. That would also make dirent and CMSIS possible.
3. Reading the data takes about 3 seconds with 98 libraries, 1.7 with 63. Look at the index in `src/match.cpp`.
4. Try the Action with the new version on macOS and Windows too.

Dates: development until 20 January 2027, only checks and bug fixes from 21 January, last version on 23 January, end on 25 January.

## Known gaps

- SQLite before 3.5.2 has no single-file download. 3.6.16.1, 3.9.3, 3.12.0, 3.12.1, 3.18.1 and 3.18.2 have no archive either. `parse.c` and the other generated files are missing for the same versions, except 2.8.17.
- If a library and a project both took a file from a third place, the library is named as the source. Seen with number formatting code, CRC code for POWER and a list of HTTP status texts. If upstream has that code in a file of its own, `borrowed` helps.
- Local edits in files marked `built` or made from an `.in` file do not fail the check.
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
3. Make a draft pre-release with the new tag, then run the `release` workflow once. With 0.4.0 it took 23 minutes, 20 of them on Linux for the library data. `data_from` reuses the data of an older release.
4. Download the packages, check `SHA256SUMS`, run one on the measured projects and compare with `measure.py compare`. Then publish.
5. Run `try the action` once for each system that is affected.

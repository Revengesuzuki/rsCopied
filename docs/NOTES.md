# Working notes

State on 26 December 2026, with 0.5.0. Findings in other people's projects are left out on purpose: they are not written down in this repository.

## Where things stand

- 0.1.0 to 0.5.0 are published as pre-releases. 0.5.0 knows 102 libraries and has packages for macOS, x64 Linux and x64 Windows.
- The Action was tried on all three systems with 0.5.0, with a clean copy, an edited copy and an accepted edit. The published Linux package gave the same results on set 5 and on the official downloads as the local build.
- 0.3.0 was measured on sets 1 to 3 and 0.4.0 on set 4. 0.5.0 was measured on set 5 and once more on 156 older projects.

| Set | How it was chosen | Files | As upstream | Other comments | Changed | Made by the build | Holds library code |
|---|---|---:|---:|---:|---:|---:|---:|
| 1 | 55 well-known projects | 138,865 | 4,202 | 82 | 362 | 1 | 74 |
| 2 | 55 others | 170,113 | 2,834 | 24 | 305 | 3 | 95 |
| 3 | 60, by the rule in `tools/pick.py` | 22,145 | 339 | 6 | 15 | 0 | 8 |
| 4 | the next 60 by that rule | 15,292 | 853 | 2 | 81 | 0 | 4 |
| 5 | the next 60 by that rule | 33,119 | 1,520 | 3 | 67 | 0 | 18 |

Sets 1 to 3 were counted with 63 libraries, set 4 with 98, set 5 with 102. `tools/verify.py` finds nothing wrong in set 5 and in the 156 older projects.

What was wrong before 0.5.0:

- The `miniz.h` in miniz's own release files 2.0.0 to 2.2.0 was called changed, because upstream packs it a little differently than the parts in Git suggest. After that came up in set 5, two scripts were written that run rsCopied where nothing may be called changed. `tools/official.py` takes 181 official downloads and `tools/trees.py` takes upstream's own trees at several releases of every library. With 0.4.0 the first finds 184 such files in 46 downloads, most of them in lwIP, FreeType and GLFW 2. The second found 196 more, most of them in Catch2, before its findings went into the recipes.
- `tools/copies.py` looks at random copies of a file from all over GitHub. If unrelated projects share the same "edit", it is a version the data lacks. It showed that JsonCpp's single file of 2011 to 2015 was put together without `json_batchallocator.h`, and that Catch2's `include` folder was missing.
- FreeType, GLFW and meshoptimizer ship other libraries with edits of their own (`theirs`). A copy of FreeType seemed to hold an edited zlib.
- A version older than the first one known was called changed, or not reported at all if little of it was left. In random copies from GitHub's code search that was so for 18 of 60 `core_cm3.h`, 7 of 40 `core_cm4.h` and 17 of 60 `dirent.h`.

Reading the data and building the index took 2.2 seconds with 0.4.0 on the machine used here and takes 0.5 now. The index is a sorted table instead of a hash map.

## Older or newer than the data

If a file states a version outside the range that upstream's versions of this file state, it is not compared. Files without a version follow when most of the copy is outside. Two things keep real edits visible: a file that is much closer to a version in the middle is still compared, because forks start counting from 1 again, and for "newer" the version has to be a plain number, because forks write things like 1.3-ours.

The libraries added for this: CMSIS-Core (public history from 4.3, but versions 1.30 to 3.x are everywhere) and dirent (from 1.20). MikkTSpace has no useful version number. Its older copies turned out to be Blender's, tag by tag, so that is an entry of its own.

Still left out: FatFs (its site refused downloads here), the Khronos headers (generated, history starts in 2016), CMSIS-DSP (`arm_math.h`).

## Next

The files of an archive are now read in a fixed order, so the data comes out the same on every machine. That is in `main` but not in 0.5.0.

1. Measure on the next 60 projects of `tools/pick.py`, look at every changed and partial file, fix false alarms with a test first.
2. Add downloads to `tools/official.txt`: older versions of the libraries that are there, and the ones that have release files but are missing.
3. Prepare the first full release, due by 10 January: README from the view of somebody who has never seen it, all three packages, the Action.

Dates: development until 20 January 2027, only checks and bug fixes from 21 January, last version on 23 January, end on 25 January.

## Known gaps

- SQLite before 3.5.2 has no single-file download. 3.6.16.1, 3.9.3, 3.12.0, 3.12.1, 3.18.1 and 3.18.2 have no archive either. `parse.c` and the other generated files are missing for the same versions, except 2.8.17.
- If a library and a project both took a file from a third place, the library is named as the source. Seen with number formatting code, CRC code for POWER and a list of HTTP status texts. If upstream has that code in a file of its own, `borrowed` helps.
- Local edits in files marked `built`, made from an `.in` file, or older or newer than the data do not fail the check.
- The data will age. A copy newer than the data is recognised only if the file states its version.
- A library rewritten in another style, such as Lua 3.1 turned into C++, is mostly "holds library code".
- The macOS program is not notarized.
- A formatter that breaks a macro over several lines adds backslashes, so such a file is "with other comments" even if the comments are the same.
- Upstream's tests and examples are mostly left out of the recipes, so edits in them are not seen.
- `tools/trees.py` still finds one file, in zlib-ng's old tag v1.2.8-jtkv4.
- lwIP's older `contrib` comes from Savannah. If that server is down, the data cannot be built.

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
python3 tools/official.py build/rscopied downloads             # 1 GB the first time
python3 tools/trees.py build/rscopied cache
python3 tools/copies.py build/rscopied miniz-copies miniz.c
```

`tools/measured.txt` holds hashes of the projects used so far. `pick.py` skips them; add the hashes it prints when a set is done.

## Making a release

1. Branch `next` from `main`, open a pull request, merge it, delete the branch. The tests run on Linux when `main` changes. Windows and macOS are started by hand.
2. Raise the version in `CMakeLists.txt`, `action.yml` and the example in `README.md`. They must match the tag.
3. Make a draft pre-release with the new tag, then run the `release` workflow once. With 0.5.0 it took 16 minutes, with 0.4.0 23, most of them on Linux for the library data. `data_from` reuses the data of an older release.
4. Download the packages, check `SHA256SUMS`, run one on the measured projects and compare with `measure.py compare`. Then publish.
5. Run `try the action` once for each system that is affected.

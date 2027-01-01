# Working notes

State on 1 January 2027. 3.1.0 has fixes only and is meant to be the end of the work. Findings in other people's projects are left out on purpose: they are not written down in this repository.

## Where things stand

- 0.1.0 to 0.5.0 were pre-releases, 1.0.0 is the first full release, 1.0.1 to 1.0.9 fix its data and 1.0.10 the program. 1.0.10 knows 121 libraries and the edited copies in 34 bigger projects, and has packages for macOS, x64 Linux and x64 Windows.
- 0.3.0 was measured on sets 1 to 3 and 0.4.0 on set 4. 0.5.0 was measured on set 5 and on 156 older projects, 1.0.0 on set 6, 1.0.1 on set 7, 1.0.2 on sets 8 and 9, 1.0.3 on set 10, 1.0.4 on set 11, 1.0.5 on sets 12 and 13, 1.0.6 on set 14, 1.0.7 on set 15, 1.0.8 on set 16, 1.0.9 on set 17, 1.0.10 on set 18, 1.0.11 on set 19. 1.0.12 has the program and the data of 1.0.11, only the action is different. 2.0.0 and 3.0.0 have the data of 1.0.11 too, which was built on the same day. 3.1.0 was measured on set 20.

| Set | How it was chosen | Files | As upstream | Other comments | Changed | Made by the build | Holds library code |
|---|---|---:|---:|---:|---:|---:|---:|
| 1 | 55 well-known projects | 138,865 | 4,202 | 82 | 362 | 1 | 74 |
| 2 | 55 others | 170,113 | 2,834 | 24 | 305 | 3 | 95 |
| 3 | 60, by the rule in `tools/pick.py` | 22,145 | 339 | 6 | 15 | 0 | 8 |
| 4 | the next 60 by that rule | 15,292 | 853 | 2 | 81 | 0 | 4 |
| 5 | the next 60 by that rule | 33,119 | 1,520 | 3 | 67 | 0 | 18 |
| 6 | the next 60 by that rule | 23,831 | 729 | 0 | 39 | 0 | 16 |
| 7 | the next 60 by that rule | 18,195 | 532 | 1 | 60 | 0 | 13 |
| 8 | the next 60 by that rule | 19,646 | 639 | 0 | 28 | 0 | 1 |
| 9 | the next 60 by that rule | 11,549 | 350 | 2 | 12 | 0 | 2 |
| 10 | the next 60 by that rule | 25,119 | 1,003 | 221 | 39 | 11 | 3 |
| 11 | the next 60 by that rule | 18,317 | 1,094 | 66 | 110 | 0 | 11 |
| 12 | the next 60 by that rule | 12,310 | 753 | 6 | 12 | 0 | 6 |
| 13 | the next 60 by that rule | 18,968 | 460 | 6 | 45 | 0 | 15 |
| 14 | the next 60 by that rule | 25,987 | 900 | 2 | 56 | 1 | 8 |
| 15 | the next 60 by that rule | 23,415 | 1,621 | 4 | 26 | 2 | 11 |
| 16 | the next 60 by that rule | 29,142 | 1,861 | 22 | 72 | 0 | 4 |
| 17 | the next 60 by that rule | 21,584 | 526 | 1 | 26 | 1 | 10 |
| 18 | the next 60 by that rule | 16,541 | 1,591 | 1 | 30 | 0 | 6 |
| 19 | the next 60 by that rule | 28,910 | 1,162 | 2 | 151 | 4 | 24 |
| 20 | the next 60 by that rule | 27,171 | 1,710 | 15 | 46 | 0 | 12 |

Sets 1 to 3 were counted with 63 libraries, set 4 with 98, sets 5 to 7 with 102, sets 8 and 9 with 105, set 10 with 109, set 11 with 115, set 12 with 132, set 13 with 139, set 14 with 150, set 15 with 153, sets 16 to 20 with 155. Set 15 also has eight files that are too old to compare, set 17 has one. `tools/verify.py` finds nothing wrong in sets 5 to 13, 16 to 20 and in the 156 older projects.

What was wrong before 3.1.0:

- The program was read once from beginning to end. CHANGELOG.md has what came out of it. Every fix in the program has a test that failed before.
- None of the 46 changed files in set 20 is a false alarm, and 3.0.0 and 3.1.0 say the same about all 60 projects, but for `--all`: four files with SHA-1 code "held code" of SQLite3 Multiple Ciphers, whose shell has that code from elsewhere.
- Files with a carriage return only are cut into statements in another way now. `kMagic` stays as it is, because a release with such files is hardly ever learned. If one was, learn it again.
- 60,000 damaged data files and 150,000 random merges ran under GCC's address and undefined-behaviour checks without a fault.
- A full disk and stops in the middle were tried on Ubuntu 24.04, Windows Server 2025 and macOS 15 with `--out`, `--learn` and, for the full disk, `--accept`: a disk of 8 to 32 MB with six amounts of room left, and 50 runs that were killed at different moments on each system. Every result was whole or not there, the old `rscopied.accept` stayed, and project and releases were the same afterwards. Losing power was not tried.

How 3.0.0 was tried. `--learn` is in `src/learn.cpp`:

- As a check, zlib, lz4, ENet, hiredis and RapidJSON were learned from their own release tags, without the usual data, and the 42 projects were looked at with both. A file counts here if at least one of the two finds it. For ENet all 70 have the same answer but for one comment. For zlib 323 have the same, 9 are changed instead of as upstream and one has other comments, because code from between two releases is not known, 111 are found that the usual data gives to one of zlib's relatives, and 2 are missed. RapidJSON has only four releases, and most copies come from between them: 180 are called changed that are as upstream. This is the limit that the README names first.
- The macro with the version was found for four of the five. lz4 has other numbers in its tags.
- game-music-emu was learned as a library that the data really does not have. One of the 42 projects has it, 118 of 121 files as in 0.6.4 and three with edits. Two chip emulators in the same project come from the place where game-music-emu has its own from, and were named as changed copies of it.
- 3,000 data files with random damage and a right checksum ran under GCC's address and undefined-behaviour checks: refused or read, no fault. So did 240 rounds of learning from damaged files. In the half of them without zero bytes, which make a file no text, a release always found itself.
- On Linux, as an ordinary user: releases, project, home folder and the folder for temporary files are the same before and after, also if they can only be read. A full disk leaves nothing. Stopped at 39 moments, the data file was whole or not there. `strace` shows no network, no other program and one file that is written.
- Folders called `::error::x` are refused, and files with a line break in their name are left out. Links and pipes in a release are not read.
- Nobody else has tried it yet, and no library with more than 40 releases was learned.

How 2.0.0 was tried. The merge is in `src/merge.cpp`, everything about folders in `src/carry.cpp`:

- The tests were written first. 150 random merges have to be the same as those of `git merge-file`, conflict marks included.
- 42 projects of the measured sets were cloned, and every changed copy whose old release could be had was taken to the next release and to the latest one, 118 runs in all, zlib, Lua, stb, libwebp, lwIP and Dear ImGui among them. 20 had no conflict and nothing left to do. Of the merged files 280 are byte for byte what Git makes of them, line ends aside. In 34 more a formatter had been at work, and they have the same statements as a merge by Git with one statement in each line. In 6 files Git has a conflict in lines next to each other and rsCopied has none; they were read and are right. The other 151 have conflicts in both, with marks in slightly different places or with less in them because of the blanks.
- Reading the new code once more showed that a file which only holds some code of the library was merged without asking which release it comes from. That was so in a few files of two projects. It has a test that failed before.
- Three results without a conflict were compiled: Dear ImGui 1.93.1, concurrentqueue 1.0.5 and zlib 1.3.1, whose own tests pass, each with the edits of an older copy. Nothing else was compiled.
- The reports without `--out` are the same as with 1.0.12 for all 42 projects.
- With a copy in which a formatter had moved blanks, one project had 313 edits by lines and has 13 now.
- 48,000 random merges and 120 damaged copies of zlib ran under GCC's address and undefined-behaviour checks. Merging a release with itself changes nothing, and merging a copy into its own release gives the copy.
- Names such as `::error::x`, `$(...)`, line breaks and terminal codes in folders, files and code; links to `/etc/passwd` and `/` in the project and in the new release; pipes in place of files; 120 MB of line ends (0.7 GB of memory).
- On Linux, as an ordinary user: the project with `.git`, both releases, the home folder and the folder for temporary files are the same before and after, also if they can only be read. A full disk, a folder that cannot be written and a file size limit leave no result under the final name. Stopped with KILL, INT and TERM at 13 different moments each, in two rounds, the result was whole or not there, and `.part` was left over 2 times of 78. `strace` shows no network, no other program and no write outside `.part`. Programs called `git`, `sh` and `curl` in the current folder and in the project did not run.
- Windows and macOS only ran the tests, which cover links, places for the result and line ends, but no full disk and no stop in the middle.

What was wrong before 1.0.12:

- `gh` left `.local/state` in the home folder when the action ran on Linux. `try-action.yml` compares the project, the home folder and the folder for temporary files now, and that failed with 1.0.11. The action keeps the notes of `gh` in its own folder and deletes them, and it turns off the usage reports of `gh`.
- `tools/format.py` with seed 32 shows one file of fmt as changed. That is right: the GNU style made `U "..."` out of `U"..."`, which is other code. Seed 31 finds nothing.

What was wrong before 1.0.11:

- Two of 153 changed files in set 19 were false alarms. OpenSSH's `crc32.c` was called a changed RetroArch: it has the same name and the same table of numbers. In a file with the right name such rows count, but the ten telling statements that a lone file needs have to be more than numbers now. Of 37 copies of `crc32.c` with a table, 4 were called changed and none is.
- The second was `ioapi_mem.c`, which minizip-ng has from Justin Fletcher. His version of 2003 is older than the repository, and 15 of 40 random copies were called changed. It is `borrowed` now.
- Set 18 had no false alarm. `tools/trees.py` and the 437 downloads of `tools/official.py` found nothing with the data of 1.0.10.
- `tools/format.py` is new. It runs clang-format on random files of upstream and looks whether rsCopied calls them changed. With 1.0.10 a port of FreeRTOS was, because a string of assembly was cut within a run of blanks. ppp was, because `$Id: ... $` was cut in two, and HIDAPI, because `L"a" L"b"` was not read as one string. All three have a test that failed before.
- What is left is not wrong: clang-format sorts `using` lines unless it is told not to, and in one header of simdjson it breaks an `#if`. It takes longer than 20 seconds for a few big files, which were left out.
- rsCopied kept the text of every file it had matched until the end, and all lines of a file with edits. An edited `inflate.c` with 120 MB of line ends took 4.5 GB, twelve with 120 MB of blanks 2 GB. Both take less than 0.7 GB now. It keeps the stated version and the lines it shows, and files from 4 MB on are read one after the other. The test for this runs on Linux only.
- An edited line that ends with a letter of two bytes or more was shown without it. In a tree that is too deep to open, every folder below the limit was listed. Both have a test that failed before.
- Sets 17 and 18 give the same results as with 1.0.10. A round of random strings under GCC's address checks found a read before the start of an empty statement in the new code, before it was released. That has a test too.

What was wrong before 1.0.10. Most of it came up when everything was read once more from start to end, with folders in mind that somebody has prepared:

- `--accept` wrote through a link. If the folder came with an `rscopied.accept` that points somewhere else, the file there was overwritten if it was empty, held only notes or did not exist. It has to be a file now. The new list is written next to the old one and then takes its place, so a full disk does not cost the old one.
- On Windows and macOS a program found through `PATH` took `rscopied.dat` from the current folder. It asks the system where it is now.
- On Windows letters outside the system's own code page became question marks, and the edited lines of such a file were not shown. A manifest asks for UTF-8. Windows knows that since version 1903 of Windows 10; before that, such names still have question marks.
- A string of 2 MB in many lines took 22 seconds, because 1.0.9 looked at all of it for every line. Raw strings without an end were slow in the same way. A file of 100 MB with nothing but semicolons took 3.3 GB of memory. A file with more than 16 million statements is "not checked" now, and files from 16 MB on are read one after the other.
- JSON held bytes that are not UTF-8 if a file name did. Names from `rscopied.accept` were printed as they are, with a carriage return in them if somebody had put one there.
- On a system that allows no more threads it stopped. It goes on with the ones it has.
- `rscopied` starts no other program. `rscopied-build` starts git, curl and cmake by name, and on Windows cmd.exe looks into the current folder first. That is turned off now.
- One of 27 changed files in set 17 was a false alarm: somebody's `jconfig.h` for Linux under another name. It looks most like `win/jconfig.h`, which is `built` now too. All overlay lists were made again, and only the one of GZDoom is different: its `jconfig.h` is gone for the same reason.
- 460 files at a time with random edits, cut off, in UTF-16 or full of noise did not make a build with GCC's address and undefined-behaviour checks fail. That was tried on Linux only.

All but the memory, the threads and the noise have a test that failed before. For the faults that only Windows and macOS had, it failed there. The data has the same bytes with the old and the new way of reading strings.

What was wrong before 1.0.9:

- Six of 78 changed files in set 16 were false alarms. Two were Mbed TLS's `threading.h`, called RetroArch's, and Linux's list of error numbers, called Mbed OS's. `tools/overlay.py` also takes files that only have the name of a changed one, because a project may move a file. That had let in Mbed TLS, glslang, `lwipopts.h` and others that belong to no library here. All overlay files were compared with data that knows only the libraries, and the ones that no version fits were looked at. The recipes leave those out now, and `overlay.py` reads `files` of the recipe too.
- lwIP's old `arch.h` has the list of error numbers as well. Without Mbed OS the list was blamed on BadVPN's and Espressif's `arch.h`, so these two are left out.
- Two files of concurrentqueue were called changed because a formatter had cut long strings in two. `"a" "b"` counts as `"ab"` now. Hashes in an `rscopied.accept` do not fit any more if the file has such strings, so it has to be accepted again.
- The last two were SQLite's `csv.c` and `userauth.c` as wxSQLite3 has them. In 300 random copies of `csv.c`, `userauth.c` and `carray.c`, 69 were called changed with 1.0.8 and 24 are now. wxSQLite3 and its successor, SQLite3 Multiple Ciphers, are overlays now. `sqlite3patched.c` of the second is left out: it would be 9 MB for each of 94 releases.
- `tools/verify.py` took all blanks out before it compared, and so called one right finding in each of sets 14, 15 and 16 wrong. It keeps the blanks in strings now when it looks at changed files, and joins strings as rsCopied does.

What was wrong before 1.0.8:

- One of 27 changed files in set 15 was a false alarm: a `ftconfig.h` that FreeType's `configure` had written. It looks most like the one for VMS, which is `built` now. Six of 144 random copies had been called changed for the same reason. `configure` also turns on options in `ftoption.h`. Those six are in the recipe, and every other edit in that file is still reported.
- `tools/verify.py` calls one file of set 15 wrong that is right. The number of blanks in a string was changed, and the script takes all blanks out before it compares.
- LuaJIT had no releases, because upstream has deleted its tags. A copy of 2.0.5 was "several versions". The commits are still there, and OpenResty's repository has kept the tags, so the recipe names 22 of them. The downloads that Debian has kept from 2.0.0-beta9 to 2.1.0-beta3 are called what they are.
- 1,247 downloads of the libraries were found on the mirrors of NetBSD, OpenBSD, OpenWrt and MacPorts, 774 of them different ones, and compared by name. Next to LuaJIT only SQLite 3.12.0 had a wrong name. It is in the data now, with 3.6.16.1, 3.12.1 and 3.18.2. The source id in the last three was compared with the commit of the release; 3.6.16.1 is older than source ids and comes from sqlite.org. 3.12.0 and 3.12.1 come from the mirror of Linux From Scratch, because sqlite.org does not have them any more.
- Two of these downloads hold files of another library's name: lz4's `platform.h` was called a changed p7zip, and miniz's fuzzers a changed zlib-ng. Both have them from a third place.
- LodePNG got a new file, `lodepng_color.cpp`, on 28 December 2026. `tools/trees.py` showed it. After that it finds nothing, and neither does `tools/official.py` with its 437 downloads.
- PlatformIO installed Unity 2.5.2 with an edit of its own for years, so people who commit `.pio` had a changed `unity.c`. The package server gives the file only to PlatformIO. It is in `data/old`, taken from three projects that have the same one next to a `.piopm` that says 2.5.2. PlatformIO's 2.6.0 and 2.6.1 are upstream's.
- 12,839 random copies of files with 87 names were compared with the histories of about 100 projects. 1,952 were called changed with 1.0.7 and 1,894 are now. DeSmuME's 7-Zip (18 copies in 9 projects), RetroArch's zlib, 7-Zip and stb (16 in 9) and the Unity of Mbed OS (11 in 6) are in the data since then. Hardly any came from JUCE's libpng and libjpeg.
- Firefox, FLTK, GDAL, Perl, ROOT, Varnish and AOSP's libjpeg are left out. Nearly all their copies are in forks of the same project, or, with FLTK and Perl, copies of FreeType's zlib and of the libjpeg in microcontroller projects would have got their name. Other projects have the APNG patch for libpng too, but each with another version of libpng or with edits on top.
- The recipes have a test of their own (`test_recipes`). It takes lines from the real `data/libraries.txt` and checks the false alarms of sets 14 and 15 and the two from the mirrors.

What was wrong before 1.0.7:

- Two of 62 changed files in set 14 were false alarms. `ngx_queue.h` of nginx was called a changed hiredis, and it is `borrowed` now. `jsimdcfg.inc` is made by libjpeg-turbo's build up to 1.5, so it is `built`. Four more had their edits from PlutoVG and PHP.
- `tools/verify.py` calls one file of set 14 wrong that is right. Somebody turned `__asm xor` into `__asmxor`, and the script takes all blanks out before it compares.
- Until now nobody looked whether a release gets its own name. 1,593 packages from snapshot.debian.org, 1,119 downloads from the libraries' own sites and the 418 of `tools/official.txt` were compared by name this time, and `official.py` and `trees.py` do so from now on. They print a release that is called something else.
- 15 tags hold other code than the release does, as with utfcpp: Expat 1.95.1, FreeType 2.2.1, 2.3.0 and 2.3.5, ENet 1.3.0, 1.3.4 and 1.3.9, GLM 0.9.0.4, 0.9.0.6, 0.9.1.2 and 0.9.6.3, libpng 1.2.36 and 1.5.12, ppp 2.4.2 and nlohmann/json 3.10.1. Four more are in FreeRTOS: 4.6.1, 4.7.0, 4.7.2 and 8.2.2. The recipes name the commit that equals the download, or take the download if there is none. Two files of the official FreeRTOS 8.2.2 and one of GLM 0.9.0.4 and 0.9.0.6 were called changed.
- Nanopb from 0.3.9.7 and from 0.4.3 on was "unreleased code". The recipe took the files in `spm_headers`, which only include the real ones, for other versions of them.
- Snappy 1.0.0 to 1.1.2 have no tags and were unreleased code too. The history says which commits they are.
- zlib 1.2.0.1 to 1.2.0.4 were called Intel's zlib. One file has another place in zlib's recipe than in the two forks, so a fork seemed to have one file more in common.
- OpenResty's LuaJIT, BadVPN's lwIP and Codec 2's KISS FFT are libraries of their own. More than 40 files of OpenResty's were called changed.
- 5,083 random copies of files with 43 names were compared with the releases of 23 projects and the histories of 12. 1,058 were called changed with 1.0.6 and 762 are now. All 175 copies of `plutovg-stb-image.h` come from PlutoVG or from JUCE, and 57 of 62 `php_http_parser.c` are PHP's. NodeMCU, GZDoom, Mbed OS, NXP's MCUXpresso SDK and esp-tflite-micro have fewer. All of them are in the data.
- RT-Thread, OpenZFS, Rubber Band and Soundpipe are left out, because the copies are nearly all forks of the same project. NXP's lwIP has three copies. None came from the CMSIS or lwIP of Silicon Labs, Nuvoton, Infineon, Xilinx, Particle or Arduino's SAMD core.
- In the 1,593 packages from Debian 41 files are called changed instead of 640: 23 in FreeType 1 and ppp 2.2.0f, which are older than the histories, 11 in test releases of Lua and 7-Zip, 4 in the two early downloads of libpng that are left as they are, and 3 in a test of Mongoose.
- `tools/overlay.py` put old versions of CMSIS into the list of Mbed OS, because the library itself is only known from 4.3 on. 426 copies that are too old to compare would have been called changed or part of Mbed OS. It leaves out what is only older or newer now.

What was wrong before 1.0.6:

- Two of 47 changed files in set 13 were false alarms, both from the real utfcpp 2.3. What the data had under that number was a state from before 2.2.4: it came from a project whose `ReleaseNotes` hold a half-finished merge. The real 2.3 is the same in 36 projects, two of them with its notes, and it has `starts_with_bom`, which the comment in 2.3.1 calls new in 2.3.
- utfcpp 2.0 is in the data. It is 2.1 without `peek_next`, the one thing that the notes of 2.1 say is new. The old "2.3" is now three equal files from three other projects, without a version.
- In random copies of `checked.h`, `core.h` and `unchecked.h` from 108 projects, 170 of 347 files were called changed and 79 are now.
- 2,680 random copies of files with 51 names were compared with the releases of 40 projects that carry edited libraries. Of 25 changed copies of poly2tri's `sweep.cc`, 19 are Assimp's. Six of 23 changed `kiss_fft.h` are from Speex, four of 12 `nanosvgrast.h` from FLTK's fork, four of 19 `expat.h` from Apple, three of 14 `jdmainct.c` and `jdatadst.c` from DCMTK, and a few of `http_parser.c` and `etharp.c` from Espressif's SDKs. All of these are in the data now, and 440 of the 2,680 are called changed instead of 484.
- Next to no copy came from FreeBSD, GDCM, Godot, ITK, JUCE, OpenCV, Opus, Qt, ReactOS, Rockbox, STM32Cube or VTK, so they are left out. Two of 14 changed `bzlib.c` are GZDoom's.
- The last line of the output counted the bigger projects as libraries. It names both numbers now.
- `tools/official.py` (418 downloads) and `tools/trees.py` find nothing with the data of 1.0.6. SourceForge was slow and dropped downloads on 27 December, so the first of them needed a second run.
- The README has pictures. The one in the packages is without them, because they are not in there.

What was wrong before 1.0.5:

- Four of 16 changed files in set 12 were false alarms. Three were ports of FreeRTOS with another number of blanks in their assembly strings. Blanks in assembly do not count any more. The fourth was the UTF-8 check that simdjson has from fastvalidate-utf-8. It is `borrowed` now, and so is Eigen's `cblas.h`.
- New libraries are minizip-ng, Node's zlib, LLVM's BLAKE3 and Espressif's TLSF.
- Many copies do not come from the library but from a bigger project that has edited it. All of LVGL 9.3's Expat was called changed, 19 files, with its LodePNG, lz4, TLSF and stb. Such projects are entries of the kind `overlay` now. They hold only the files that the project has changed, for every release.
- An overlay's file stays with the overlay, even in a folder full of the original's files. Before, such a file went to the original, which is still right for other forks.
- A file was compared in full with the six files that have the most in common with it. zlib alone has seven relatives now, so it is ten, and files that state an older or newer version are never dropped.
- rsCopied ran on 4,165 random copies of files with 90 more names. 699 were called changed with 1.0.4 and 563 are now.

To find the projects, the files called changed were looked up by their hash in the release tags of 82 big projects. A clone with `--depth 1 --filter=blob:none` of all tags is small. `tools/overlay.py` then writes the list of a project that was hit: rsCopied runs on every release, and each file it calls changed goes into `data/archives`.

What was wrong before 1.0.4:

- Five of 115 changed files in set 11 were false alarms: SDL has its own version of HIDAPI. It is a library of its own now.
- An edited copy of stb_sprintf 1.10 was called too new. The commit that made it 1.10 changed only the number in a comment, and the data kept the first version it had seen with that code, 1.09.
- If two libraries have the same file, the first in `data/libraries.txt` should be named. With more than 16 candidates the sort mixed them up.
- `tools/official.py` found nothing with the data of 1.0.3. Its only alarms came from entries added since and are fixed.
- rsCopied ran on 93 more repositories that code comes from, and on 5,229 random copies of files with 147 names. Many were called changed because the code or the edits come from a third place. The copies in the last column have edits that are not from there:

| File | Called | Comes from | Copies | Changed before | Changed now |
|---|---|---|---:|---:|---:|
| `utilbitmap.c` | FreeType | X Window System | 45 | 43 | 0 |
| `xtensa_timer.h`, `xtensa_rtos.h`, `xtensa_context.h`, `xtensa_config.h` | FreeRTOS | Cadence | 180 | 79 | 0 |
| `kbtree.h`, `kopen.c`, `kseq.h`, `ksw.c`, `kvec.h` | klib | BWA | 223 | 121 | 53 |
| `kdq.h`, `kalloc.h`, `kalloc.c` | klib | minimap2 | 132 | 44 | 8 |
| `PMurHash.c`, `PMurHash.h` | MurmurHash | Shane Day | 81 | 28 | 0 |
| `hidapi.h` | HIDAPI | SDL | 39 | 21 | 1 |
| `adler32_simd.c` | Chromium's zlib | Cloudflare's zlib | 45 | 17 | 7 |
| `crc_folding.c` | Chromium's zlib, zlib-ng | Intel's zlib | 45 | 16 | 11 |
| `mpmc_bounded_queue.h` | spdlog | Dmitry Vyukov | 33 | 8 | 0 |
| `ansi2knr.c` | libjpeg-turbo | Ghostscript | 40 | 7 | 0 |
| `grisu2.h` | simdjson | Alexander Bolz | 12 | 5 | 0 |
| `lua.h`, `lauxlib.h` | Lua | LuaJIT | 71 | 14 | 10 |

- `assetsys.h`, which holds miniz, was called a changed tinyexr. tinyexr holds miniz too, and that part is no sign of tinyexr any more.
- Unchanged copies got the wrong name as well: `sssort.c` and `trsort.c` of libdivsufsort were taken for zstd, `lapacke.h` for Eigen, `isadetection.h` for simdjson.
- New entries are LuaJIT, SDL's HIDAPI, Cloudflare's and Intel's zlib, and klib as BWA and minimap2 have it. The rest is `borrowed` now.

What was wrong before 1.0.3:

- Six of 45 changed files in set 10 were false alarms. Five were `pnglibconf.h`, into which libpng's build writes the version of zlib. It is `built` now, and so is `jconfig.h` of libjpeg. Of 40 random copies each, 12 and 17 had been called changed. The sixth was `mozzconf.h`, which Chromium's zlib has from Mozilla (20 of 40 copies).
- Libraries were blamed for the code they started from. `dtoa_milo.h` was called a changed RapidJSON in 32 of 40 copies. FiniteStateEntropy was called a changed zstd. klib's files are older than its repository: 13 of 40 copies of `ksort.h` and 12 of `kstring.c` are the ones from SAMtools or HTSlib. All of these are libraries of their own now, and so is Nonius. zstd's own trees from 0.1.0 to 1.5.6 are still all zstd.
- `anet.c` from Redis is `borrowed` for hiredis, `kdtree_single_index.h` from FLANN for nanoflann, `dragonbox.h` for fmt and Atmel's chip headers for FreeRTOS.
- A file "held code" of zlib-ng or Expat because both have a table that is the same everywhere, for example the one for CRC-32. For a file that is mostly something else, ten telling statements in common have to be more than numbers now.
- rsCopied ran on 85 more repositories that libraries take code from, and on 3,263 random copies of about 90 different files. Redis's `dict.c`, `adlist.c`, `ae.c`, `intset.c`, `zmalloc.c`, `quicklist.c`, `rax.c` and `listpack.c` are not blamed on any library, so Redis did not become an entry.

What was wrong before 1.0.2:

- Set 8 had one changed file that was no copy: the `gettimeofday` for Windows that lwIP's port has from a web page. Set 9 had none.
- Sets 6 and 7 had such files too, so they were looked for on purpose this time. rsCopied ran on 137 repositories that libraries take code from: C libraries, OpenGL headers, checksum and string code. Two libraries were blamed for a lot of it. Code from ppp was called a changed lwIP (25 files), and `sds.c` from Redis a changed hiredis (20 of 30 random copies, 10 with the new data). ppp and sds are libraries of their own now, and so is readerwriterqueue, whose `atomicops.h` was taken for concurrentqueue.
- Clara was called a changed Catch2 and divsufsort a changed zstd. string-view-lite, OpenGL's `glcorearb.h`, the clock from portable-snippets and lists of error names "held code" of simdjson, Dear ImGui, munit, miniaudio and dr_libs. They are `borrowed` or `theirs` now. For that, `borrowed` works on downloads too: Dear ImGui's loader is made from `glcorearb.h`, but that header is not in its repository.
- About 1,500 old downloads were compared, from snapshot.debian.org and from the mirrors that NetBSD, OpenBSD, OpenWrt and MacPorts keep. SQLite's `config.h.in` was called changed in 3.5.9 and 3.6.10, and spdlog's `tests/test_sink.h` in 0.17.0. `config.h.in` is left out now, because every program with autoconf has one.
- Three downloads differ from the final release and are left as they are. Debian has libpng 1.2.13 and 1.2.27 from the day before, with another date in them, and MacPorts has a SQLite 3.51.0 whose source id ends in `-experimental`.

What was wrong before 1.0.1:

- utfcpp's own release 2.3.4 of 2013 was called changed. The tag `v2.3.4` was made in 2015 with other code, and the history has nothing older. Of 94 copies of `checked.h` found with GitHub's code search, 62 were called changed, 35 of them this release. The releases 2.1, 2.2.4, 2.3, 2.3.1, 2.3.2 and 2.3.4 are in the data now, the tag is left out, and 19 of the 94 are changed.
- `stb_image.c` and `stb_vorbis.c` state their version in a way that the recipe did not know, so old copies were called changed instead of too old. In a search for 29 old versions of stb_image that was so for all of 1.27 to 1.31.
- stb_truetype 0.3, 0.5 and 0.6c and stb_image 1.29 to 1.31 are in the data. Their history in Git starts with 0.7 and 1.33.
- Four of 64 changed files in set 7 were no copies: a list of error numbers and two PPP headers, which lwIP has from elsewhere. They are `borrowed` now.
- 286 source packages of 56 projects from snapshot.debian.org were looked at once, because Debian keeps upstream's downloads. They showed that Expat's `expat.h.in`, zstd's `dibio.c` in `programs` and the LZMA SDK's old `Branch` folder were missing. 25 downloads were added to `tools/official.txt`.

What was wrong before 1.0.0:

- Three of 42 changed files in set 6 were no copies: a class of a few lines that everybody writes the same way, and code that pybind11 has from LLVM. Such files upstream are `borrowed` now, and a changed file with fewer than ten telling statements in common needs a second file of the library next to it.
- 197 more official downloads went into `tools/official.txt`. Twelve files in them were called changed. Expat 1.95.0 differs from Git only in what CVS filled into `$Header$`, so filled-in keywords count as empty now, in strings and in comments. That also turned 18 of 39 "with other comments" into "as upstream". Lua 1.0 and 2.4 and the LZMA SDK 4.65 had folders that their recipes left out.
- The link to upstream was broken for releases that Git does not have, such as GLFW 2.7.
- uthash is known from 1.0 of 2006 instead of 1.9.7, from its downloads on SourceForge. 4 of 18 random copies were older than 1.9.7.
- The packages unpacked into the current folder and could overwrite a README there. They hold one folder now.

What was wrong before 0.5.0:

- The `miniz.h` in miniz's own release files 2.0.0 to 2.2.0 was called changed, because upstream packs it a little differently than the parts in Git suggest. After that came up in set 5, two scripts were written that run rsCopied where nothing may be called changed. `tools/official.py` took 181 official downloads and `tools/trees.py` takes upstream's own trees at several releases of every library. With 0.4.0 the first finds 184 such files in 46 downloads, most of them in lwIP, FreeType and GLFW 2. The second found 196 more, most of them in Catch2, before its findings went into the recipes.
- `tools/copies.py` looks at random copies of a file from all over GitHub. If unrelated projects share the same "edit", it is a version the data lacks. It showed that JsonCpp's single file of 2011 to 2015 was put together without `json_batchallocator.h`, and that Catch2's `include` folder was missing.
- FreeType, GLFW and meshoptimizer ship other libraries with edits of their own (`theirs`). A copy of FreeType seemed to hold an edited zlib.
- A version older than the first one known was called changed, or not reported at all if little of it was left. In random copies from GitHub's code search that was so for 18 of 60 `core_cm3.h`, 7 of 40 `core_cm4.h` and 17 of 60 `dirent.h`.

Reading the data and building the index took 2.2 seconds with 0.4.0 on the machine used here and takes 0.5 now. The index is a sorted table instead of a hash map.

## Older or newer than the data

If a file states a version outside the range that upstream's versions of this file state, it is not compared. Files without a version follow when most of the copy is outside. Two things keep real edits visible: a file that is much closer to a version in the middle is still compared, because forks start counting from 1 again, and for "newer" the version has to be a plain number, because forks write things like 1.3-ours.

The libraries added for this: CMSIS-Core (public history from 4.3, but versions 1.30 to 3.x are everywhere) and dirent (from 1.20). MikkTSpace has no useful version number. Its older copies turned out to be Blender's, tag by tag, so that is an entry of its own.

Versions from before a history, whose downloads are gone, are in `data/old` with a line in `data/archives`. The label `-` there means that the file is no release of the whole library. These are the rules for such a file:

- It comes from copies found with GitHub's code search. Copies with the same code are one group.
- The chosen group has nothing that neither the version before nor the one after it has, except what the version history in the file explains. Edits that spread from one project to many are found that way: more copies of stb_truetype 0.5 have an edited line than have not.
- For utfcpp the copies that also hold `ReleaseNotes` say which release they are. All 22 projects with the notes of 2.2.4 have the same three files. Look at the whole of the notes: one project had a merge conflict in them. stb_image 1.30 rests on a single copy that differs from 1.31 in 14 lines, most of them the leaks 1.31 says it fixed.
- The dates of utfcpp before 2.3.2 are not known. The ones in the list only give the order and are not shown (`dates-from`).

stb_image before 1.29 stays too old to compare. Good copies of 1.03, 1.08, 1.09, 1.14, 1.16 and 1.18 exist, but not of 1.12, 1.27 and 1.28, and a version missing in the middle would be called changed. stb_image 0.50 is still on the author's site.

Still left out: FatFs (its site refused downloads here), the Khronos headers (generated, history starts in 2016), CMSIS-DSP (`arm_math.h`).

## Next

There is no more work planned. If somebody goes on:

1. Measure on the next 60 projects of `tools/pick.py` (set 21), look at every changed and partial file, fix false alarms with a test first.
2. Look for libraries that have got new source files since their recipe was written, as LodePNG has. `tools/trees.py` shows them only if they look like another file of the library.
3. Rebuild the data before each release, so that new versions of the libraries are in it. `rscopied-build` never updates what is in the cache, so start with an empty cache folder. That takes 21 minutes with two cores.
4. Look for more forks and overlays. `tools/copies.py` shows them as edits that many projects share. For a project that might be one, run what `tools/overlay.py` does and look up the hashes of random copies among its changed files. Not looked at yet: what else package managers such as PlatformIO and Arduino hand out with edits, as with Unity 2.5.2.
5. Run `tools/overlay.py` for all overlays before a release. Their lists do not grow by themselves. The program it runs must not know the overlays, so build the data without the last section of `data/libraries.txt` for it. The 29 of 1.0.7 took about 30 minutes, the clones included, since blobs are fetched in one go. The lists for Node and LLVM were made by hand.

## Plan for 2.0.0 and 3.0.0

A new first number needs something big that people notice when they use the program. Fixes, checks and documents get a small number.

2.0.0 takes edits along to a later release.

3.0.0 can be taught libraries. Until then rsCopied was of no use for anything outside of its list, and most of what people paste around is not on it: a company's own library, or a public one that is not among the 121. To add one, somebody had to write a recipe, build `rscopied-build`, and have the history in Git and on the network. Now the releases are enough. Two other ideas were left out. A list of all pasted libraries in a format such as CycloneDX is only another way to print what `--json` has already. Finding code that is in two of somebody's own projects needs no library data, so it would be another program.

## Known gaps

- SQLite before 3.5.2 has no single-file download. 3.9.3 and 3.18.1 have no archive either. `parse.c` and the other generated files are missing for the same versions, except 2.8.17.
- If a library and a project both took a file from a third place, the library is named as the source. Seen with number formatting code, CRC code for POWER and a list of HTTP status texts. If upstream has that code in a file of its own, `borrowed` helps.
- Local edits in files marked `built`, made from an `.in` file, or older or newer than the data do not fail the check.
- The data will age. A copy newer than the data is recognised only if the file states its version.
- FiniteStateEntropy and zstd have files in common. If only one of them is in a project, zstd is not always the one that is named.
- Edits in `pnglibconf.h` and `jconfig.h` are not reported, not even if somebody made them by hand.
- A library rewritten in another style, such as Lua 3.1 turned into C++, is mostly "holds library code".
- The macOS program is not notarized.
- A formatter that breaks a macro over several lines adds backslashes, so such a file is "with other comments" even if the comments are the same. A string that was cut in two does that as well.
- A changed copy of one very small file, or of one that is nearly all numbers, is not reported if no other file of the library is with it.
- A SQLite that somebody has put together with options that leave parts out is a changed one. No download is like it, and its tables of numbers are all different.
- The scripts in `tools/` and `rscopied-build` were only tried on Ubuntu. The tests run a small `rscopied-build` on Windows and macOS.
- `borrowed` files are not reported at all, so edits in them are not seen: FreeType's `pcfutil.c`, the `xtensa_*` files of FreeRTOS, `ioapi_mem.c` of minizip-ng, `to_chars.hpp` of nlohmann/json and others.
- COLAMD 2.1 and 2.3 are still "holds library code" of Eigen, with `--all` only.
- Upstream's tests and examples are mostly left out of the recipes, so edits in them are not seen.
- lwIP's older `contrib` comes from Savannah and utfcpp 2.3.2 from snapshot.debian.org, SQLite 3.12.0 and 3.12.1 from ftp.osuosl.org. If one of them is down, the data cannot be built. On 26 December 2026 SourceForge answered with error 503 for a while. `rscopied-build` lets curl try eight times since then, which takes about four minutes. The overlays need about 3,600 single files, and one of them failed on 27 December because the connection broke, which curl did not count as a reason to try again. After 1.0.6 it does (`--retry-all-errors`, curl 7.71 or newer). What is in the cache stays, so the build can go on where it stopped. Before a release, look whether `downloads.sourceforge.net` answers with 200.
- FreeType 1 is another library than FreeType 2, but a few of its headers are called changed copies of early FreeType 2.

- A library learned with `--learn` has only the releases it was given. There is no history between them, no `borrowed` code and no dates.
- Learned releases that are called by their day: a newer copy is called changed, because only plain numbers count as newer.
- An edited file with a carriage return only at the end of its lines is not merged.
- A merge knows lines, not C. If upstream renames a function, an edit that calls it by the old name goes over without a conflict.
- In a file that is not code, nothing tells whether it comes from another release than the rest. Its differences are taken for edits, and all of them are listed.
- Files that upstream puts together for a release, such as miniz's, are not in a checkout of its repository. With one as the old folder rsCopied stops.

## Decisions

- Learned data is a file of its own that has to be named with `--also`. It is never picked up from the scanned folder, because that may come from anybody.
- People keep such files. If a version cuts code into statements in another way, as 1.0.9 and 1.0.11 did, raise the number in `kMagic` in `src/data.cpp`, so that old files are refused instead of giving wrong answers.
- The old and the new release are folders the user has unpacked. The data has no source text, and fetching something would mean going online.
- An edited file from another release than the old folder is not merged. The merge would see what upstream did in between as edits and undo it. It is found by statements that tell the copy from the old release only because its origin does, and that the new release has like the old one.
- What cannot be merged is not written, so copying the result over the project never loses anything. It is listed, and the exit code is 1.
- The data holds hashes and no source text. A unit is a statement, a long comma list or a preprocessor directive, without comments and blanks.
- A file counts as a changed copy from 70% shared units. Below that it "holds library code" and is shown only with `--all`.
- Rows made only of numbers are evidence only if the file name fits. Unrelated projects share key tables and CRC constants.
- A fork gets near matches only when the original does not fit better. The kernel's xxHash, SDL's HIDAPI, zlib-ng and the zlib of Chromium, Cloudflare and Intel are entries of their own.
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
python3 tools/format.py build/rscopied cache formatted        # needs clang-format
python3 tools/overlay.py without-overlays/rscopied clones LVGL
```

`pick.py` and `copies.py` ask GitHub through `gh`. The same searches work in a browser: `api.github.com/search/repositories` answers 10 requests a minute without a login (all of step 1 takes 215 requests), and the code search page returns JSON with the headers `Accept: application/json` and `X-Requested-With: XMLHttpRequest`.

`tools/measured.txt` holds hashes of the projects used so far. `pick.py` skips them; add the hashes it prints when a set is done.

## Making a release

1. Branch `next` from `main` and open a pull request. The tests run on Linux when `main` changes. Windows and macOS are started by hand.
2. Raise the version in `CMakeLists.txt`, `action.yml` and the example in `README.md`, and add it to `CHANGELOG.md`. They must match the tag.
3. Make a draft release with the new tag, then run the `release` workflow once, on `next`. Merge only when the packages are checked, and publish right after that with `main` as the target of the tag. The README and the action in `main` then never point to a release that is not there. It takes about 20 minutes, most of them on Linux for the library data. With 1.0.5 the Windows and macOS jobs waited half an hour for a machine. `data_from` reuses the data of an older release.
4. Download the packages, check `SHA256SUMS`, run one on the measured projects and compare with `measure.py compare`. Then publish.
5. The published `rscopied.dat` should have the SHA-256 of one built here from an empty cache. If not, look at what moved in between. All branches are in the data and not only the main one, so compare `git ls-remote` with the refs of the fresh cache. Put them where they were when the workflow ran and build again. The file also holds the day it was built, in UTC. With 1.0.4, 1.0.5 and 1.0.6 the files were the same then. With 1.0.7 they were not: the workflow saw a branch of lz4 that was rewritten soon after, with one more version of a file. The log of the Linux job has a line with counts for each library and the time. All 149 others have the same counts, and Eigen had a new commit. For 1.0.5 the late branches were in Expat, nlohmann/json, simdjson and zlib-ng, and Eigen had a new commit. For 1.0.6 it was stb_image_resize 2.53, pushed a minute after the workflow started. For 1.0.8 it was libjpeg-turbo's branch `3.1.x`, and the files are the same with it. `git log` shows the time of each new commit, so only the ones from before the end of the clones count.
6. Run `try the action` once for each system that is affected.

# Changelog

The numbers behind the entries are in [docs/NOTES.md](docs/NOTES.md).

## 3.1.0 (1 January 2027)

Fixes only.

- Taking edits along: blanks count in `Makefile.in` and other Makefiles. An edit that only put a tab in place of blanks was lost there, or the other way round.
- Edits are found in files with the line ends of old Macs, a carriage return only. Most of them were missed, and files were called changed that are not. If such a file has edits, `--out` leaves it to you.
- Learned libraries: 1.2-rc1 comes before 1.2. The candidate was called the latest release.
- Learned libraries: releases called by their day, such as 2026-01-31, are listed as later releases, and `--list` does not say 1970-01-01 any more.
- Learned libraries: in a folder such as `kit_1_83_0` the macro that states 1.83.0 is found.
- `rscopied.accept` can be saved with a byte order mark, as some editors on Windows do.
- An option without its value is named as that and not as unknown.
- Links to upstream have `%20` in place of blanks.
- A data file with a file but no version of it is refused. It could make the program read outside its memory.
- `--all` does not take SHA-1 code for a part of SQLite3 Multiple Ciphers.
- `rscopied-build --only` with a name that is not in the list is an error, and `cmake --install` takes the library data along if it is there.

## 3.0.0 (31 December 2026)

- rsCopied can be taught a library: `rscopied --learn NAME --out FILE DIR...` makes library data from unpacked releases, and `--also FILE` looks for copies of that library too. This works for libraries that are not public. The file holds no source text.
- Taking edits along works with these libraries as well.
- The action has an input `also` for such files.

## 2.0.0 (31 December 2026)

- rsCopied takes the edits in a copy along to a later release: `rscopied --old DIR --new DIR --out DIR folder`. It merges the release the copy comes from, the copy and the release to go to, writes the result to a new folder and lists every edit, conflict and file that is left to you. Nothing else is written, and it stays off the network.
- A folder whose name starts with `::` is printed with `./` in front, because GitHub Actions would take the line for a command.

## 1.0.12 (31 December 2026)

- The action leaves nothing in the home folder. `gh` had put a folder for its own notes there on Linux.

## 1.0.11 (31 December 2026)

- Big files that hold next to nothing do not fill the memory any more. An edited `inflate.c` with 120 MB of line ends behind it took 4.5 GB.
- The last letter of an edited line is shown if it is not an English one.
- A folder that is too deep to open is "not checked" once and not once for each folder in it.
- A checksum file such as OpenSSH's `crc32.c` is not called a changed RetroArch any more because both have the usual table, and Justin Fletcher's `ioapi_mem.c` not a changed minizip-ng.
- Three more things that formatters do are no edits: cutting a string of assembly between two blanks, a wide string such as `L"..."`, or a keyword such as `$Id: ... $` in two. A file with such a string in `rscopied.accept` has to be accepted again.

## 1.0.10 (31 December 2026)

- `--accept` refuses to write if `rscopied.accept` is a link. A folder from somebody else could make it overwrite another file.
- On Windows and macOS a program found through `PATH` uses the data next to it and not an `rscopied.dat` in the current folder.
- File names with any letters work on Windows 10 1903 and newer. JSON is always UTF-8.
- Long strings cut into many lines are read quickly again. 1.0.9 took 22 seconds for 2 MB.
- A file with more than 16 million statements is "not checked" instead of taking all memory.
- libjpeg's settings for one computer do not count as changed under another file name either.

## 1.0.9 (31 December 2026)

- Mbed TLS and Linux's list of error numbers are not taken for edited copies any more. The first was new in 1.0.8.
- A string that a formatter has cut in two does not count as an edit. A file with such strings in `rscopied.accept` has to be accepted again.
- Edited copies from wxSQLite3 and SQLite3 Multiple Ciphers are known.

## 1.0.8 (31 December 2026)

- LuaJIT copies get a version.
- FreeType's `ftconfig.h` is not called changed when `configure` wrote it.
- Edited copies from RetroArch, DeSmuME and PlatformIO's Unity Test are known, and four more versions of SQLite.

## 1.0.7 (27 December 2026)

- 19 tags that hold other code than the release does are replaced by the release.
- Edited copies from eight more projects are known, and three more forks.

## 1.0.6 (27 December 2026)

- Edited copies from Assimp, Speex, DCMTK, ESP-IDF, the ESP8266 SDK, Apple and FLTK are known.
- utfcpp 2.3 is the real one, and 2.0 is known.

## 1.0.5 (27 December 2026)

- Copies that came from a bigger project such as LVGL or CPython are named as theirs.
- Blanks inside assembly strings do not count as an edit.

## 1.0.4 (26 December 2026)

- Six more libraries, most of them forks whose copies were called changed.
- An edited copy of a library's last version is not called too new any more.

## 1.0.3 (26 December 2026)

- `pnglibconf.h` and `jconfig.h` are "made by the build".
- Four more libraries.

## 1.0.2 (26 December 2026)

- ppp, sds and readerwriterqueue are libraries of their own. Their code was taken for lwIP, hiredis and concurrentqueue.

## 1.0.1 (26 December 2026)

- utfcpp's own release 2.3.4 is not called changed any more.
- Old copies of stb_image and stb_vorbis are too old to compare instead of changed.

## 1.0.0 (26 December 2026)

- What CVS or Subversion filled into a keyword such as `$Id$` does not count as an edit. A file with one in `rscopied.accept` has to be accepted again.
- Each package unpacks into a folder of its own.

## 0.5.0 (26 December 2026)

- A copy that is older or newer than the data is not compared, and rsCopied says so.
- Reading the data takes a quarter of the time.

## 0.4.0 (25 December 2026)

- 35 more libraries, and SQLite's separate source files.
- Generated files are not called changed because another build made them.

## 0.3.0 (25 December 2026)

- A package for macOS, and the Action runs there.

## 0.2.0 (25 December 2026)

- 20 more libraries.
- The Action works on Windows.

## 0.1.0 (25 December 2026)

- The first version, with 42 libraries.

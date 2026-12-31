# SPDX-License-Identifier: GPL-3.0-or-later
"""Writes the list of files that a bigger project has changed in its copies.

  python3 tools/overlay.py RSCOPIED CLONES NAME...

RSCOPIED must not know the project itself: take the data of a release that is older
than its entry, or build without it. For each NAME below, all releases are fetched
into CLONES without their files, then the files in the folders given here that fit
"files" in the recipe. rscopied
runs on every release. A file it calls changed goes into the project's list in
data/archives, and so do other versions of that file that it does not know.
"""
import collections
import hashlib
import json
import os
import re
import subprocess
import sys
import tempfile

from common import HERE, recipes

GITHUB = "https://raw.githubusercontent.com/{}/{{tag}}/{{path}}"
# Library: repository, address of a file, tags with the label as group 1, folders.
PROJECTS = {
    "LVGL": ("https://github.com/lvgl/lvgl", GITHUB.format("lvgl/lvgl"), r"v([89]\.[\d.]+)", "src"),
    "Mesa": ("https://gitlab.freedesktop.org/mesa/mesa.git", "https://gitlab.freedesktop.org/mesa/mesa/-/raw/{tag}/{path}",
             r"mesa-(2[1-9]\.\d+\.0)", "src/util/blake3 src/util/xxhash.h src/imgui"),
    "Linux": ("https://github.com/torvalds/linux", GITHUB.format("torvalds/linux"), r"v([4-9]\.\d+)",
              "lib/zstd lib/lz4 lib/zlib_inflate lib/zlib_deflate lib/zlib_dfltcc include/linux/zstd.h include/linux/zstd_lib.h "
              "include/linux/zstd_errors.h include/linux/lz4.h include/linux/zlib.h include/linux/zutil.h include/linux/zconf.h"),
    "CPython": ("https://github.com/python/cpython", GITHUB.format("python/cpython"), r"v([23]\.\d+\.\d+)",
                "Modules/expat Modules/zlib"),
    "EDK II": ("https://github.com/tianocore/edk2", GITHUB.format("tianocore/edk2"), r"edk2-stable(\d+(?:\.\d+)?)",
               "BaseTools/Source/C MdeModulePkg/Library"),
    "SDL_image": ("https://github.com/libsdl-org/SDL_image", GITHUB.format("libsdl-org/SDL_image"), r"release-([\d.]+)", "."),
    "scikit-learn": ("https://github.com/scikit-learn/scikit-learn", GITHUB.format("scikit-learn/scikit-learn"),
                     r"(\d+\.\d+(?:\.\d+)?)", "sklearn/utils"),
    "p7zip": ("https://github.com/p7zip-project/p7zip", GITHUB.format("p7zip-project/p7zip"), r"v([\d.]+)", "C"),
    "POCO": ("https://github.com/pocoproject/poco", GITHUB.format("pocoproject/poco"), r"poco-([\d.]+)-release",
             "Foundation/src Foundation/include/Poco XML/src XML/include"),
    "ZipArchive": ("https://github.com/ZipArchive/ZipArchive", GITHUB.format("ZipArchive/ZipArchive"), r"v?(\d[\d.]*)", "."),
    "wxWidgets": ("https://github.com/wxWidgets/wxWidgets", GITHUB.format("wxWidgets/wxWidgets"), r"v(\d+\.\d+\.\d+)",
                  "src/expat src/zlib src/png src/jpeg 3rdparty"),
    "U-Boot": ("https://github.com/u-boot/u-boot", GITHUB.format("u-boot/u-boot"), r"v(20\d\d\.\d\d)",
               "lib/lzma lib/zstd lib/zlib lib/lz4.c lib/lz4 lib/xxhash.c lib/bzip2 lib/bzlib.c lib/bzlib_private.h include/bzlib.h"),
    "Assimp": ("https://github.com/assimp/assimp", GITHUB.format("assimp/assimp"), r"v\.?(\d+\.\d+(?:\.\d+)?)", "contrib"),
    "SpeexDSP": ("https://github.com/xiph/speexdsp", GITHUB.format("xiph/speexdsp"), r"[Ss]peex(?:DSP)?-(\d[\w.]*)",
                 "libspeexdsp libspeex"),
    "DCMTK": ("https://github.com/DCMTK/dcmtk", GITHUB.format("DCMTK/dcmtk"), r"DCMTK-(3\.\d\.\d)",
              "dcmjpeg/libijg8 dcmjpeg/libijg12 dcmjpeg/libijg16"),
    "Expat (Apple)": ("https://github.com/apple-oss-distributions/expat", GITHUB.format("apple-oss-distributions/expat"),
                      r"expat-(\d[\d.]*)", "expat"),
    "ESP-IDF": ("https://github.com/espressif/esp-idf", GITHUB.format("espressif/esp-idf"), r"v(\d+\.\d+(?:\.\d+)?)",
                "components/http_parser components/nghttp components/json components/lwip"),
    "ESP8266 SDK": ("https://github.com/espressif/ESP8266_NONOS_SDK", GITHUB.format("espressif/ESP8266_NONOS_SDK"),
                    r"v(?:ersion_)?(\d+\.\d+(?:\.\d+)?)", "third_party"),
    "PlutoVG": ("https://github.com/sammycage/plutovg", GITHUB.format("sammycage/plutovg"), r"v(\d[\d.]*)", "source stb"),
    "JUCE": ("https://github.com/juce-framework/JUCE", GITHUB.format("juce-framework/JUCE"), r"([4-9]\.\d+\.\d+)",
             "modules/juce_graphics modules/juce_core/zip"),
    "PHP": ("https://github.com/php/php-src", GITHUB.format("php/php-src"), r"php-([5-9]\.\d+\.\d+)",
            "sapi/cli ext/hash/xxhash ext/hash/murmur"),
    "NodeMCU": ("https://github.com/nodemcu/nodemcu-firmware", GITHUB.format("nodemcu/nodemcu-firmware"),
                r"(\d\.\d(?:\.\d+)*(?:-\w+?)?_\d+)", "app/lua app/lua53 app/lwip app/include/lwip app/include/netif"),
    "Mbed OS": ("https://github.com/ARMmbed/mbed-os", GITHUB.format("ARMmbed/mbed-os"),
                r"(?:mbed-os-|mbed_lib_)(\d+\.\d+\.\d+|rev\d+)", "cmsis libraries/mbed/targets/cmsis libraries/net/lwip "
                "features/FEATURE_LWIP features/lwipstack connectivity/lwipstack features/frameworks/unity"),
    "MCUXpresso SDK": ("https://github.com/nxp-mcuxpresso/mcux-sdk", GITHUB.format("nxp-mcuxpresso/mcux-sdk"),
                       r"MCUX_(\d+\.\d+\.\d+)", "CMSIS"),
    "esp-tflite-micro": ("https://github.com/espressif/esp-tflite-micro", GITHUB.format("espressif/esp-tflite-micro"),
                         r"v(\d[\d.]*)", "third_party components"),
    "GZDoom": ("https://github.com/ZDoom/gzdoom", GITHUB.format("ZDoom/gzdoom"), r"g(\d+\.\d+\.\d+)",
               "bzip2 lzma zlib jpeg-6b libraries/bzip2 libraries/lzma libraries/zlib libraries/jpeg libraries/miniz"),
    "RetroArch": ("https://github.com/libretro/RetroArch", GITHUB.format("libretro/RetroArch"), r"v(\d+\.\d+(?:\.\d+)*)",
                  "deps libretro-common"),
    "DeSmuME": ("https://github.com/TASEmulators/desmume", GITHUB.format("TASEmulators/desmume"), r"release_(\d+_\d+_\d+\w?)",
                "desmume/src/windows/File_Extractor desmume/src/frontend/windows/File_Extractor"),
    "wxSQLite3": ("https://github.com/utelle/wxsqlite3", GITHUB.format("utelle/wxsqlite3"), r"v([\d.]+)",
                  "sqlite3/secure/src sqlite3secure/src"),
    "SQLite3 Multiple Ciphers": ("https://github.com/utelle/SQLite3MultipleCiphers", GITHUB.format("utelle/SQLite3MultipleCiphers"),
                                 r"v([\d.]+)", "src"),
    "StormLib": ("https://github.com/ladislav-zezula/StormLib", GITHUB.format("ladislav-zezula/StormLib"), r"v([\d.]+)", "src"),
}
CODE = re.compile(r"\.(c|h|cc|cpp|hpp|m|inc)$")
# A version from before the library's known ones is no edit of the project either.
GOOD = ("same", "comments", "generated", "older", "newer")


def numbers(label):
    return [int(n) for n in re.findall(r"\d+", label)]


def update(program, clones, name):
    url, address, tags, folders = PROJECTS[name]
    ours = re.compile(recipes()[name]["files"])
    repo = os.path.join(clones, re.sub(r"\W", "_", name))

    def git(*args, text=None):
        return subprocess.run(["git", "-C", repo, *args], stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, input=text).stdout

    if not os.path.isdir(repo):
        os.makedirs(repo)
        git("init", "-q")
        for key, value in (("remote.origin.url", url), ("remote.origin.promisor", "true"),
                           ("remote.origin.partialclonefilter", "blob:none"), ("gc.auto", "0"), ("maintenance.auto", "false")):
            git("config", key, value)
    have = set(git("tag").decode().split())
    found = re.findall(r"refs/tags/(\S+)", git("ls-remote", "--refs", "--tags", "origin").decode())
    found = [t for t in found if re.fullmatch(tags, t)]
    new = [f"refs/tags/{t}:refs/tags/{t}" for t in found if t not in have]
    for i in range(0, len(new), 20):
        git("fetch", "-q", "--depth", "1", "--filter=blob:none", "--no-tags", "origin", *new[i:i + 20])

    releases = []
    for tag in found:
        day = git("log", "-1", "--format=%cs", tag).decode().strip()
        rows = [line.split(None, 3) for line in git("ls-tree", "-r", tag, *folders.split()).decode().splitlines()]
        label = re.fullmatch(tags, tag)[1]
        label = label.replace("_", ".") if re.fullmatch(r"\d+(_\d+)+\w?", label) else label
        releases.append((day, label, tag, {p: b for _, kind, b, p in rows
                                           if kind == "blob" and CODE.search(p) and ours.search(p)}))
    releases.sort(key=lambda r: (r[0], numbers(r[1])))
    wanted = sorted({b for r in releases for b in r[3].values()})
    here = set(git("cat-file", "--batch-all-objects", "--batch-check=%(objectname)").decode().split())
    missing = [b for b in wanted if b not in here]
    for i in range(0, len(missing), 3000):  # one by one, git needs a connection for each
        git("-c", "fetch.negotiationAlgorithm=noop", "fetch", "-q", "origin", "--no-tags", "--no-write-fetch-head",
            "--recurse-submodules=no", "--filter=blob:none", "--stdin", text="\n".join(missing[i:i + 3000]).encode())
    text, blobs, at = {}, git("cat-file", "--batch", text="\n".join(wanted).encode()), 0
    while at < len(blobs):
        end = blobs.index(b"\n", at)
        blob, _, size = blobs[at:end].decode().split()
        text[blob] = blobs[end + 1:end + 1 + int(size)]
        at = end + int(size) + 2
    alike = {b: hashlib.sha1(re.sub(rb"\s", b"", t)).digest() for b, t in text.items()}

    state, done = {}, set()
    for _, _, _, files in releases:
        if not files or str(files) in done:
            continue
        done.add(str(files))
        with tempfile.TemporaryDirectory() as to:
            for path, blob in files.items():
                os.makedirs(os.path.dirname(os.path.join(to, path)), exist_ok=True)
                with open(os.path.join(to, path), "wb") as f:
                    f.write(text[blob])
            r = subprocess.run([program, "--json", "--all", to], stdout=subprocess.PIPE)
        for m in (m for c in json.loads(r.stdout)["copies"] for m in c["files"]):
            base = m["path"].endswith(os.path.basename(m["upstream_path"]))
            state.setdefault((m["path"], alike[files[m["path"]]]), m["state"] if m["state"] != "part" or base else "other")
    paths = {path for (path, _), s in state.items() if s not in GOOD + ("other",)}
    # The project may move a file and change it too much to be recognised after that.
    names = {os.path.basename(p) for p in paths}
    known = {path for path, _ in state}
    paths |= {p for r in releases for p in r[3] if os.path.basename(p) in names and p not in known}

    out, first, seen = [], {}, {}
    for day, label, tag, files in releases:
        now = tuple((p, alike[b]) for p, b in sorted(files.items()) if p in paths and state.get((p, alike[b])) not in GOOD)
        if now in seen:
            out.append(f"{label} {day} ={seen[now]}")
        elif now:
            seen[now] = label
            out += [f"{label} {day} " + first.setdefault(f, address.format(tag=tag, path=f[0])) for f in now]
    with open(os.path.join(HERE, "..", "data", "archives", recipes()[name]["archives"]), "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(out) + "\n")
    print(name, len(releases), "releases,", len(first), "files,", dict(collections.Counter(state.values())), flush=True)


if __name__ == "__main__":
    for project in sys.argv[3:]:
        update(os.path.abspath(sys.argv[1]), sys.argv[2], project)

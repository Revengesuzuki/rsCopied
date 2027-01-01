# SPDX-License-Identifier: GPL-3.0-or-later
"""Checks findings against upstream without using any of rscopied's own code.

  python3 tools/verify.py CACHE PROJECTS RESULTS

CACHE is the folder rscopied-build used. A file reported "as upstream" must be
the upstream file, blanks aside. Failing that its code must be the same once GCC
has taken the comments out. A "changed" file must differ from every version of a
file by that name in upstream's history. Anything else is printed. Files that
upstream joins from parts are put together by its own recipe first. Files that
rscopied finds too old or too new to compare are not looked at. Needs git and gcc.
"""
import collections
import glob
import hashlib
import os
import re
import subprocess
import sys
import urllib.parse

from common import HERE, archives, findings, git, recipes, slug

CACHE, PROJECTS, RESULTS = sys.argv[1:4]
LIBS = recipes()
C_FILES = (".c", ".h", ".m", ".cc", ".cpp", ".hh", ".hpp", ".inc", ".in", ".inl")


def squeeze(b):
    return re.sub(rb"\s+", b"", b[3:] if b[:3] == b"\xef\xbb\xbf" else b)


def spliced(b):
    return re.sub(rb"\\\r?\n", b" ", b).replace(b"\r", b"")


def joined(b):
    """One string for each that is written in parts, as in "a" "b"."""
    one = rb'"(?:\\.|[^"\\\n])*"'
    return re.sub(rb"'(?:\\.|[^'\\\n])*'|" + one + rb"(?:\s*" + one + rb")*",
                  lambda m: m[0] if m[0][:1] == b"'" else b'"' + b"".join(p[1:-1] for p in re.findall(one, m[0])) + b'"', b)


def code(b):
    r = subprocess.run(["gcc", "-fpreprocessed", "-dD", "-E", "-P", "-x", "c++", "-"],
                       input=spliced(b), capture_output=True)
    return squeeze(joined(r.stdout))


def bare(b):
    """Comments out, strings kept with their blanks. Quicker than GCC for whole histories."""
    return squeeze(joined(re.sub(rb'//[^\n]*|/\*.*?\*/|("(?:\\.|[^"\\\n])*"|\'(?:\\.|[^\'\\\n])*\')',
                                 lambda m: (m[1] or b" ").replace(b" ", b"\1" if m[1] else b" "), spliced(b), flags=re.S)))


def repos(lib):
    return [os.path.join(CACHE, slug(url)) for url in LIBS[lib].get("git", [])]


def show(lib, rev, path):
    return next((b for b in (git(r, "show", f"{rev}:{path}") for r in repos(lib)) if b), None)


def downloads(lib, name):
    """Label and text of every file called name in a library's archives."""
    for label, _, url in archives(LIBS[lib]):
        folder = os.path.join(CACHE, slug(url)) if "://" in url else os.path.join(HERE, "..", "data", url)
        for f in glob.glob(os.path.join(folder, "**", name), recursive=True):
            with open(f, "rb") as b:
                yield label, b.read()


# How three projects join their files, taken from their own scripts.
def join_miniz(rev, name):
    ext = name[-1]
    text = lambda n: (show("miniz", rev, n) or b"").decode("latin1")
    s = text("miniz." + ext) + " ".join(text(f"miniz_{n}.{ext}")
                                        for n in (["common"] if ext == "h" else []) + ["tdef", "tinfl", "zip"])
    for n in ("miniz", "miniz_common", "miniz_tdef", "miniz_tinfl", "miniz_zip", "miniz_export"):
        s = s.replace(f'#include "{n}.h"', "")
    top = "#ifndef MINIZ_EXPORT\n#define MINIZ_EXPORT\n#endif\n" if ext == "h" else '#include "miniz.h"\n'
    return (top + s).encode("latin1")


def split_httplib(rev, name):
    header, source, inside = [], ['#include "httplib.h"\n', "namespace httplib {\n"], False
    for line in (show("cpp-httplib", rev, "httplib.h") or b"").decode().splitlines(True):
        if "// " + "-" * 76 in line:
            inside = not inside
        elif inside:
            source.append(line.replace("inline ", ""))
        else:
            header.append(line)
    return "".join(header if name.endswith(".h") else source + ["} // namespace httplib\n"]).encode()


def join_jsoncpp(rev, name):
    script = (show("JsonCpp", rev, "amalgamate.py") or b"").decode()
    which = {"json.h": 0, "json-forwards.h": 1, "jsoncpp.cpp": 2}[name]
    block = re.split(r"\n\s+(?:header|source) = AmalgamationFile\(\s*source_top_dir\s*\)", script)[1:][which]
    out = []
    for m in re.finditer(r"(?<!#)(?:header|source)\.add_(text|file)\(\s*(.*?)\s*\)$", block, re.M):
        if "#" + m[0].strip() in block:
            continue
        if m[1] == "text":
            q = re.match(r'"(.*?)"(?: % (\w+))?$', m[2]) or re.match(r"'(.*?)'(?: % (\w+))?$", m[2])
            if q:
                out.append(q[1].replace("%s", "json/json.h"))
        elif "LICENSE" not in m[2]:
            n = re.findall(r"""["']([^"']+)["']""", m[2])[-1].replace("\\", "/")
            if "/" not in n:
                n = ("include/json/" if "INCLUDE_PATH" in m[2] else "src/lib_json/") + n
            out.append((show("JsonCpp", rev, n) or b"").decode())
    if which == 2 and "#error" in script:
        first = next(i for i, x in enumerate(out) if x.startswith("#include"))
        out.insert(first + 1, '#ifndef JSON_IS_AMALGAMATION\n'
                              '#error "Compile with -I PATH_TO_JSON_DIRECTORY"\n#endif')
    return "\n".join(out).encode()


def sources(lib, m):
    """Upstream's text for a match, from the link it was given or from a download."""
    path, name = m["upstream_path"], os.path.basename(m["upstream_path"])
    version = m["upstream_version"].split(" to ")[-1]
    released = re.fullmatch(r"[\w.-]+", version)
    link = re.search(r"/(?:blob|\+)/(?P<rev>[^/]+)/(?P<path>.+)$|/tree/(?P<path2>.+)\?id=(?P<rev2>.+)$", urllib.parse.unquote(m["upstream_link"]))
    out = []
    if lib == "miniz" and path.startswith("release/"):
        out.append(join_miniz(version if released else m["commit"], name))
    elif lib == "cpp-httplib" and path.startswith("split/"):
        out.append(split_httplib("v" + version if released else m["commit"], name))
    elif lib == "JsonCpp" and path.startswith("dist"):
        out.append(join_jsoncpp(version if released else m["commit"], name))
    elif link:
        out.append(show(lib, link["rev"] or link["rev2"], link["path"] or link["path2"]))
    if m["commit"]:
        out += [show(lib, m["commit"], p) for p in (path, name)]
    out += [text for label, text in downloads(lib, name) if label in (version, "-")]
    return [b for b in out if b]


history, versions = {}, {}


def hashes(lib, name):
    """Every version of files called name, without comments and blanks."""
    if (lib, name) in versions:
        return versions[lib, name]
    if lib not in history:
        by = history[lib] = collections.defaultdict(set)
        for r in repos(lib):
            for line in git(r, "rev-list", "--objects", "--all").decode(errors="replace").split("\n"):
                blob, _, p = line.partition(" ")
                if p.endswith(C_FILES):
                    by[os.path.basename(p)].add((r, blob))
    found = {hashlib.md5(bare(text)).digest(): label for label, text in downloads(lib, name)}
    # Git names a blob once, so zconf.h.in can hide behind zconf.h.
    blobs = history[lib].get(name) or {b for n, bs in history[lib].items() if n.split(".")[0] == name.split(".")[0] for b in bs}
    for r in {r for r, _ in blobs}:
        cat = subprocess.Popen(["git", "-C", r, "cat-file", "--batch"], stdin=subprocess.PIPE, stdout=subprocess.PIPE)
        for blob in (b for at, b in blobs if at == r):
            cat.stdin.write(blob.encode() + b"\n")
            cat.stdin.flush()
            size = int(cat.stdout.readline().split()[2])
            found[hashlib.md5(bare(cat.stdout.read(size))).digest()] = blob
            cat.stdout.read(1)
        cat.stdin.close()
        cat.wait()
    versions[lib, name] = found
    return found


count = collections.Counter()
for project, copy, m in findings(RESULTS):
    lib, state = copy["library"], m["state"]
    if state not in ("same", "comments", "changed"):
        continue
    mine = open(os.path.join(PROJECTS, project, m["path"]), "rb").read()
    if state == "changed":
        known = hashes(lib, os.path.basename(m["upstream_path"]))
        same = known.get(hashlib.md5(bare(mine)).digest())
        verdict = "changed: could not check" if not known else "changed: WRONG, same as " + same if same else "changed: right"
    else:
        theirs = sources(lib, m)
        if not theirs:
            verdict = state + ": could not check"
        elif any(squeeze(t) == squeeze(mine) for t in theirs):
            verdict = state + ": right"
        elif any(code(t) == code(mine) for t in theirs):
            verdict = state + ": right, only comments differ"
        else:
            verdict = state + ": WRONG"
    count[verdict.split(", same as")[0]] += 1
    if "WRONG" in verdict or "could not" in verdict:
        print(verdict, lib, project, m["path"], m["upstream_version"], m["upstream_link"])
for verdict, n in sorted(count.items()):
    print(n, verdict)
sys.exit(any("WRONG" in v for v in count))

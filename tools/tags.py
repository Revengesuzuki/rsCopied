# SPDX-License-Identifier: GPL-3.0-or-later
"""Lists release tags whose files state another version. Most are upstream
forgetting to raise a number, but some tags belong to something else.

  python3 tools/tags.py CACHE
"""
import os
import re
import sys

from common import git, recipes, slug


def stated(text, macros):
    out = []
    for name in macros.split(","):
        m = re.search(r"#\s*define\s+" + name + r'\s+"?([^"\s]+)', text)
        if not m:
            return None
        out.append(m[1])
    return ".".join(out)


for name, lib in recipes().items():
    rules = [r.split(" ", 2) for r in lib.get("version", []) if r.split(" ", 2)[1] == "define"]
    if "git" not in lib or "tags" not in lib or not rules:
        continue
    repo, files = os.path.join(sys.argv[1], slug(lib["git"][0])), re.compile(lib["files"])
    count, odd = 0, []
    for tag in git(repo, "tag").decode().split():
        m = re.match(lib["tags"], tag)
        if not m:
            continue
        count += 1
        label = next((g for g in m.groups() if g), tag)
        paths = [p for p in git(repo, "ls-tree", "-r", "--name-only", tag).decode(errors="replace").split("\n")
                 if files.search(p)]
        found = None
        for where, _, macros in rules:
            for p in [p for p in paths if where in ("*", os.path.basename(p))][:12]:
                found = stated((git(repo, "show", f"{tag}:{p}") or b"").decode(errors="replace"), macros)
                if found:
                    break
            if found:
                break
        if found and found[0].isdigit():
            a, b = ([int(x) for x in re.findall(r"\d+", s)] for s in (label, found))
            if a[:len(b)] != b[:len(a)]:
                odd.append(f"{label}={found}")
    if odd:
        print(f"{name}: {len(odd)} of {count} differ:", " ".join(odd))

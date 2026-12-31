# SPDX-License-Identifier: GPL-3.0-or-later
"""Runs clang-format on random files of upstream. That is no edit either.

  python3 tools/format.py RSCOPIED CACHE FOLDER [SEED] [COUNT]

CACHE is the folder rscopied-build used. Takes COUNT (6) files from one random
release of every library, formats them in three styles in FOLDER, which must not
exist yet, and prints each file that is only called changed after that. Sorting
includes and using lines is turned off, because that does change the order of the
code. Needs git and clang-format.
"""
import collections
import concurrent.futures
import json
import os
import random
import re
import shutil
import subprocess
import sys

from common import git, recipes, slug

STYLES = ("LLVM", "GNU", "WebKit, ColumnLimit: 60")


def scan(program, folder):
    found = json.loads(subprocess.run([program, "--json", "--all", folder], stdout=subprocess.PIPE).stdout)
    return {m["path"]: (m["state"], c["library"], [e["line"] for e in m["edits"][:3]])
            for c in found["copies"] for m in c["files"]}


def tidy(file, style):
    """It never ends on a few files, which then stay as they are."""
    try:
        subprocess.run(["clang-format", "-i", "--style={BasedOnStyle: " + style +
                        ", SortIncludes: Never, SortUsingDeclarations: Never}", file], timeout=20)
    except subprocess.TimeoutExpired:
        print("  no end:", file)


def main():
    program, cache, folder = sys.argv[1:4]
    pick = random.Random(int(sys.argv[4]) if len(sys.argv) > 4 else 1)
    count = int(sys.argv[5]) if len(sys.argv) > 5 else 6
    os.makedirs(folder)
    plain, n = os.path.join(folder, "plain"), 0
    for lib in recipes().values():
        if "git" not in lib or "tags" not in lib or "overlay" in lib:
            continue
        repo = os.path.join(cache, slug(lib["git"][0]))
        tags = [t for t in git(repo, "tag").decode().split() if re.match(lib["tags"], t)]
        tag = pick.choice(tags)
        paths = [p for p in git(repo, "ls-tree", "-r", "--name-only", tag).decode().splitlines()
                 if re.search(lib["files"], p) and re.search(r"\.(c|h|cc|cpp|hpp)$", p)]
        for path in pick.sample(paths, min(count, len(paths))):
            to = os.path.join(plain, f"{n:04}", path)
            n += 1
            os.makedirs(os.path.dirname(to))
            with open(to, "wb") as f:
                f.write(git(repo, "show", f"{tag}:{path}"))
    before, wrong = scan(program, plain), 0
    for i, style in enumerate(STYLES):
        to = os.path.join(folder, str(i))
        shutil.copytree(plain, to)
        files = [os.path.join(d, f) for d, _, names in os.walk(to) for f in names]
        with concurrent.futures.ThreadPoolExecutor() as pool:
            list(pool.map(lambda f: tidy(f, style), files))
        after = scan(program, to)
        print(style, dict(collections.Counter(state for state, _, _ in after.values())), flush=True)
        for path, what in before.items():
            now = after.get(path, ("not found",))
            if what[0] in ("same", "comments") and now[0] not in ("same", "comments"):
                wrong += 1
                print("  ", path, *now, flush=True)
    sys.exit(wrong > 0)


if __name__ == "__main__":
    main()

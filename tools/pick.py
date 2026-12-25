# SPDX-License-Identifier: GPL-3.0-or-later
"""Picks projects to measure rscopied on, by a rule that was fixed before any
result was seen, and clones them. Needs git and a gh that is signed in.

  python3 tools/pick.py FOLDER [COUNT]

1. GitHub search: C and C++, 300 to 20000 stars, not archived, no forks, at most
   300 MB. The star range is split until no query has more than 1000 results.
2. Without the projects in measured.txt and the libraries rscopied knows.
3. Sorted by the SHA-1 of "rsCopied-3 " and the lower-case full name.
4. The first COUNT (60) that can be cloned, depth 1, no submodules.

measured.txt has the hashes of projects that were used before, not their names.
Add the new ones, printed at the end, when the measurement is done.
"""
import hashlib
import json
import os
import re
import subprocess
import sys
import time

from common import HERE, RECIPES


def search(query, page=1):
    for _ in range(8):
        r = subprocess.run(["gh", "api", "-X", "GET", "search/repositories", "-f", "q=" + query,
                            "-F", "per_page=100", "-F", f"page={page}"], capture_output=True, text=True)
        if r.returncode == 0:
            time.sleep(2.1)  # 30 searches a minute
            return json.loads(r.stdout)
        time.sleep(20)
    sys.exit(r.stderr[:300])


def candidates():
    names = {}
    for lang in ("c", "c++"):
        todo = [(300, 20000)]
        while todo:
            a, b = todo.pop()
            query = f"language:{lang} stars:{a}..{b} archived:false fork:false size:<=300000"
            found = search(query)
            total = found["total_count"]
            if total > 1000 and b > a:
                mid = min(max(int((a * b) ** 0.5), a), b - 1)
                todo += [(a, mid), (mid + 1, b)]
                continue
            page = 1
            while True:
                for i in found["items"]:
                    names[i["full_name"].lower()] = i["full_name"]
                if page * 100 >= min(total, 1000):
                    break
                page += 1
                found = search(query, page)
            print(f"{lang} {a}..{b}: {total}", file=sys.stderr)
    return names


def key(name):
    return hashlib.sha1(("rsCopied-3 " + name.lower()).encode()).hexdigest()


def main():
    out = sys.argv[1]
    count = int(sys.argv[2]) if len(sys.argv) > 2 else 60
    os.makedirs(out, exist_ok=True)
    used = {l.strip() for l in open(os.path.join(HERE, "measured.txt")) if l[0] != "#"}
    known = {m.lower() for m in re.findall(r"github\.com/([^/\s]+/[^/\s]+)", open(RECIPES, encoding="utf-8").read())}
    names = candidates()
    order = sorted((n for n in names if n not in known and key(n) not in used), key=key)
    print(f"{len(names)} found, {len(order)} left", file=sys.stderr)
    done = []
    for name in order:
        if len(done) == count:
            break
        to = os.path.join(out, names[name].replace("/", "__"))
        if not os.path.isdir(to) and subprocess.run(
                ["git", "clone", "-q", "--depth", "1", "https://github.com/" + names[name], to],
                env={**os.environ, "GIT_TERMINAL_PROMPT": "0", "GIT_LFS_SKIP_SMUDGE": "1"}).returncode:
            print("cannot clone", names[name], file=sys.stderr)
            continue
        done.append(name)
    print("\n".join(key(n) for n in done))


if __name__ == "__main__":
    main()

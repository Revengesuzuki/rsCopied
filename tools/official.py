# SPDX-License-Identifier: GPL-3.0-or-later
"""Runs rscopied on official downloads. None of them is an edited copy.

  python3 tools/official.py RSCOPIED FOLDER

Fetches what official.txt lists into FOLDER, once, and prints every file of the
library itself that rscopied calls changed, older or newer. Such a file means that
a recipe misses something: a folder, a release that never got into Git, or a step
upstream takes when it packs a release. A download that gets another name than its
own is printed too: some tags in Git hold other code than the release. Other libraries
inside a download are not looked at, because upstream may well have edited those.
"""
import collections
import concurrent.futures
import json
import os
import re
import shutil
import subprocess
import sys

from common import HERE, numbers, other_name


def fetch(url, to):
    if os.path.isdir(to):
        return
    part = to + ".part"
    shutil.rmtree(part, ignore_errors=True)
    os.makedirs(part)
    name = os.path.join(part, os.path.basename(url))
    subprocess.run(["curl", "-fsSL", "--retry", "3", "-o", name, url], check=True)
    if re.search(r"\.(zip|7z|pack|tar\.\w+)$", name):
        subprocess.run(["cmake", "-E", "tar", "xf", os.path.basename(name)], cwd=part, check=True)
        os.remove(name)
    os.rename(part, to)


def is_of(url, release):
    """Whether an address names a release: 3.8.2 as 3.8.2, as 382 or, for SQLite, as 3080200."""
    long = "".join(f"{n:02}" for n in (numbers(release) + [0] * 4)[:4]).lstrip("0")
    ways = {release, re.sub(r"\D", "", release), long}
    return any(re.search(r"(?<!\d)" + re.escape(way) + r"(?!\.?\d)", url.removesuffix(".7z")) for way in ways)


def main():
    program, folder = os.path.abspath(sys.argv[1]), sys.argv[2]
    rows = [l.rstrip("\n").split("\t") for l in open(os.path.join(HERE, "official.txt"), encoding="utf-8") if l[0] != "#"]
    where = {row[1]: os.path.join(folder, re.sub(r"[/:]+", "_", row[1])) for row in rows}
    with concurrent.futures.ThreadPoolExecutor(6) as pool:
        list(pool.map(lambda url: fetch(url, where[url]), where))
    count, wrong = collections.Counter(), 0
    for library, url, *other in rows:
        r = subprocess.run([program, "--json", where[url]], stdout=subprocess.PIPE)
        found = json.loads(r.stdout)
        files = [m for c in found["copies"] if c["library"] == library for m in c["files"]]
        if not files:
            wrong += 1
            print(library, url, "not found")
        called = not other and files and other_name(found, library, lambda r: is_of(url, r))
        if called:
            wrong += 1
            print(library, url, "is called", called)
        for m in files:
            count[m["state"]] += 1
            if m["state"] in ("changed", "older", "newer"):
                wrong += 1
                print(library, url, m["path"], m["state"], m["upstream_path"], m["upstream_version"], len(m["edits"]))
    print(len(rows), "downloads", dict(count))
    sys.exit(wrong > 0)


if __name__ == "__main__":
    main()

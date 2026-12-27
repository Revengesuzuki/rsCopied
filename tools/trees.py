# SPDX-License-Identifier: GPL-3.0-or-later
"""Runs rscopied on upstream's own trees, which are not edited copies either.

  python3 tools/trees.py RSCOPIED CACHE [COUNT]

CACHE is the folder rscopied-build used. Takes COUNT (6) release tags from the whole
history of every library, or commits if it has no tags, and prints each file of the
library itself that rscopied calls changed, older or newer: a folder or a kind of file
that its recipe leaves out, although it is close to one that it has. A release that
gets another name than its tag is printed too.
"""
import collections
import json
import os
import re
import subprocess
import sys
import tempfile

from common import git, numbers, other_name, recipes, slug


def revisions(repo, lib, count):
    if "tags" in lib:
        tags = git(repo, "for-each-ref", "--sort=creatordate", "--format=%(creatordate:short) %(refname:strip=2)", "refs/tags")
        dated = [line.split() for line in tags.decode().splitlines()]
        all_of = [n for day, n in dated if day >= lib.get("since", "") and re.match(lib["tags"], n)]
    else:
        all_of = git(repo, "rev-list", "--reverse", "--first-parent", "HEAD").decode().split()
    if len(all_of) <= count:
        return all_of
    return [all_of[round(i * (len(all_of) - 1) / (count - 1))] for i in range(count)]


program, cache = os.path.abspath(sys.argv[1]), sys.argv[2]
count, wrong = collections.Counter(), 0
for name, lib in recipes().items():
    if "git" not in lib:
        continue
    repo = os.path.join(cache, slug(lib["git"][0]))
    for rev in revisions(repo, lib, int(sys.argv[3]) if len(sys.argv) > 3 else 6):
        with tempfile.TemporaryDirectory() as to:
            archive = subprocess.Popen(["git", "-C", repo, "archive", rev], stdout=subprocess.PIPE)
            subprocess.run(["tar", "xf", "-", "-C", to], stdin=archive.stdout, check=True)
            found = json.loads(subprocess.run([program, "--json", to], stdout=subprocess.PIPE).stdout)
        if "tags" in lib:
            label = next((g for g in re.match(lib["tags"], rev).groups() if g), rev)
            called = other_name(found, name, lambda r: numbers(r) == numbers(label))
            if called:
                wrong += 1
                print(name, rev, "is called", called, flush=True)
        for m in (m for c in found["copies"] if c["library"] == name for m in c["files"]):
            count[m["state"]] += 1
            if m["state"] in ("changed", "older", "newer"):
                wrong += 1
                print(name, rev, m["path"], m["state"], m["upstream_path"], m["upstream_version"], len(m["edits"]), flush=True)
print(dict(count))
sys.exit(wrong > 0)

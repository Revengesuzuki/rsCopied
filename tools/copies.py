# SPDX-License-Identifier: GPL-3.0-or-later
"""Looks at random copies of one file from all over GitHub.

  python3 tools/copies.py RSCOPIED FOLDER NAME [COUNT] [WORDS]

Asks GitHub's code search for files called NAME (that also hold WORDS), fetches
COUNT (40) of them, one for each repository, and counts what rscopied says. Then it
lists contents that several repositories share and that rscopied calls changed or
does not know. Nobody makes the same edit twice, so these are forks, or versions the
data does not have. Needs curl and a gh that is signed in.
"""
import collections
import hashlib
import json
import os
import random
import re
import subprocess
import sys
import time
import urllib.parse


def search(query, page):
    for _ in range(6):
        r = subprocess.run(["gh", "api", "-X", "GET", "search/code", "-f", "q=" + query, "-F", "per_page=100",
                            "-F", f"page={page}"], capture_output=True, text=True)
        time.sleep(7)  # 10 searches a minute
        if r.returncode == 0:
            return json.loads(r.stdout)
        time.sleep(20)
    sys.exit(r.stderr[:300])


def fetch(folder, name, count, words):
    query = f"filename:{name} {words}"
    first = search(query, 1)
    items, pages = first["items"], list(range(2, min(first["total_count"], 1000) // 100 + 1))
    for page in random.sample(pages, min(3, len(pages))):
        items += search(query, page)["items"]
    random.shuffle(items)
    seen = set()
    for i in items:
        repo = i["repository"]["full_name"]
        if len(seen) == count:
            break
        if i["name"] != name or repo in seen:
            continue
        to = os.path.join(folder, repo.replace("/", "__"))
        os.makedirs(to, exist_ok=True)
        url = f"https://raw.githubusercontent.com/{repo}/{i['url'].split('ref=')[1]}/{urllib.parse.quote(i['path'])}"
        if subprocess.run(["curl", "-fsSL", "-m", "60", "-o", os.path.join(to, name), url]).returncode == 0:
            seen.add(repo)
    print(first["total_count"], "found,", len(seen), "fetched")


def main():
    program, folder, name = sys.argv[1:4]
    if not os.path.isdir(folder):
        fetch(folder, name, int(sys.argv[4]) if len(sys.argv) > 4 else 40, sys.argv[5] if len(sys.argv) > 5 else "")
    r = subprocess.run([program, "--json", "--all", folder], stdout=subprocess.PIPE)
    known = {m["path"]: (m["state"], c["library"], m["upstream_version"], len(m["edits"]))
             for c in json.loads(r.stdout)["copies"] for m in c["files"]}
    count, alike = collections.Counter(), collections.defaultdict(list)
    for repo in sorted(os.listdir(folder)):
        path = os.path.join(folder, repo, name)
        if not os.path.exists(path):
            continue
        what = known.get(repo + "/" + name, ("not known",))
        count[what[0]] += 1
        if what[0] not in ("same", "comments", "generated"):
            with open(path, "rb") as f:
                alike[hashlib.md5(re.sub(rb"\s+", b"", f.read())).digest()].append((repo, what))
    print(name, dict(count))
    for same in sorted(alike.values(), key=len, reverse=True):
        if len(same) > 1:
            print("  ", len(same), *same[0][1], ", ".join(repo for repo, _ in same[:4]))


if __name__ == "__main__":
    main()

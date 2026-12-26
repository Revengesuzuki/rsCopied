# SPDX-License-Identifier: GPL-3.0-or-later
"""Runs rscopied on every project in a folder, or compares two such runs.

  python3 tools/measure.py run RSCOPIED PROJECTS RESULTS
  python3 tools/measure.py show PROJECTS RESULTS      changed and partial files with their first edits
  python3 tools/measure.py compare RESULTS RESULTS    what the second run says differently
"""
import collections
import json
import os
import subprocess
import sys

from common import findings


def run(program, projects, results):
    os.makedirs(results, exist_ok=True)
    count = collections.Counter()
    copies, changed = set(), set()
    for name in sorted(os.listdir(projects)):
        r = subprocess.run([program, "--json", "--all", os.path.join(projects, name)], stdout=subprocess.PIPE)
        with open(os.path.join(results, name + ".json"), "wb") as f:
            f.write(r.stdout)
        found = json.loads(r.stdout)
        count["files"] += found["files"]
        count["not checked"] += len(found["not_checked"])
    for project, _, m in findings(results):
        count[m["state"]] += 1
        if m["state"] != "part":
            copies.add(project)
        if m["state"] == "changed":
            changed.add(project)
    print(dict(count), "projects with copies:", len(copies), "with changes:", len(changed))


def show(projects, results):
    for project, copy, m in findings(results):
        if m["state"] not in ("changed", "part"):
            continue
        print(m["state"], copy["library"], project, m["path"], "<-", m["upstream_path"], m["upstream_version"],
              f"{m['shared']}/{m['units']}")
        if m["state"] == "changed":
            lines = open(os.path.join(projects, project, m["path"]), errors="replace").read().split("\n")
            for e in m["edits"][:4]:
                print(f"    {e['line']} +{e['added']}-{e['removed']}", lines[e["line"] - 1].strip()[:90])


def compare(before, after):
    def load(folder):
        return {p + "/" + m["path"]: (c["library"], m["state"], m["upstream_version"], len(m["edits"]))
                for p, c, m in findings(folder)}
    a, b = load(before), load(after)
    count, example = collections.Counter(), {}
    for k in a.keys() | b.keys():
        x, y = a.get(k), b.get(k)
        if x == y:
            count["the same"] += 1
            continue
        kind = f"{' '.join(x[:2]) if x else 'nothing'} -> {' '.join(y[:2]) if y else 'nothing'}"
        count[kind] += 1
        example.setdefault(kind, (k, x, y))
    for kind, n in count.most_common():
        print(n, kind, example.get(kind, ""))


if __name__ == "__main__":
    {"run": run, "show": show, "compare": compare}[sys.argv[1]](*sys.argv[2:])

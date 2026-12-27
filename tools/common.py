# SPDX-License-Identifier: GPL-3.0-or-later
# Shared by the scripts here: reads data/libraries.txt, git and rscopied's JSON.
import glob
import json
import os
import re
import subprocess

HERE = os.path.dirname(os.path.abspath(__file__))
RECIPES = os.path.join(HERE, "..", "data", "libraries.txt")


def recipes():
    libs = []
    for line in open(RECIPES, encoding="utf-8"):
        if line[0] in "#\n ":
            continue
        key, _, value = line.rstrip("\n").partition(" ")
        if key == "library":
            libs.append({"name": value})
        elif key in ("version", "git"):
            libs[-1].setdefault(key, []).append(value)
        else:
            libs[-1].setdefault(key, value)
    return {lib["name"]: lib for lib in libs}


def archives(lib):
    """The label, date and address of every download a library uses."""
    if "archives" not in lib:
        return []
    with open(os.path.join(HERE, "..", "data", "archives", lib["archives"]), encoding="utf-8") as f:
        rows = [line.split() for line in f]
    out = []
    for label, day, url in rows:
        if url[0] == "=":
            out += [[label, day, u] for l, _, u in out if l == url[1:]]
        else:
            out.append([label, day, url])
    return out


def numbers(label):
    """1.2.0 and R_1_2 are the same version: [1, 2]."""
    n = [int(x) for x in re.findall(r"\d+", label)]
    while n and n[-1] == 0:
        n.pop()
    return n


def other_name(found, library, fits):
    """The release that rscopied sees in a download, None if fits() is true for a copy of the library in it."""
    def whole(copy):
        return sum(m["state"] != "part" for m in copy["files"])
    copies = sorted((c for c in found["copies"] if whole(c)), key=lambda c: (c["library"] == library, whole(c)))
    if not copies or any(fits(r) for c in copies if c["library"] == library for r in c["releases"]):
        return None
    return copies[-1]["library"] + " " + copies[-1]["version"]


def slug(url):
    return re.sub("[/:]", "_", url.split("//", 1)[1])


def git(repo, *args):
    """Output of a git command as bytes, None if it failed."""
    r = subprocess.run(["git", "-C", repo, *args], capture_output=True)
    return r.stdout if r.returncode == 0 else None


def findings(results):
    """Yields project, copy and file for every match in a folder of results."""
    for f in sorted(glob.glob(os.path.join(results, "*.json"))):
        with open(f, encoding="utf-8") as j:
            for copy in json.load(j)["copies"]:
                for m in copy["files"]:
                    yield os.path.basename(f)[:-5], copy, m

"""Full disk and stops in the middle: harm.py RSCOPIED DATA SMALL-VOLUME WORK"""
import hashlib, os, shutil, subprocess, sys, time
prog, data, small, work = [os.path.abspath(a) for a in sys.argv[1:5]]
bad = 0


def check(ok, what):
    global bad
    if not ok:
        bad += 1
        print("FAILED:", what)


def tree(d):
    if os.path.isfile(d):
        return hashlib.sha256(open(d, "rb").read()).hexdigest()
    return sorted((os.path.relpath(os.path.join(r, n), d), hashlib.sha256(open(os.path.join(r, n), "rb").read()).hexdigest())
                  for r, _, f in os.walk(d) for n in f)


def run(*a):
    return subprocess.run([prog, "--data", data, *a], capture_output=True, text=True, encoding="utf-8", errors="replace")


old, new, app = [os.path.join(work, n) for n in ("zlib-1.2.11", "zlib-1.3.1", "app")]
shutil.copytree(old, os.path.join(app, "zlib"))
p = os.path.join(app, "zlib", "inflate.c")
s = open(p, newline="").read()
open(p, "w", newline="").write(s.replace("    state->wbits = (unsigned)windowBits;", "    if (windowBits == 8) windowBits = 9;\n    state->wbits = (unsigned)windowBits;"))
before = [tree(d) for d in (old, new, app)]


def jobs(at):
    return {"merge": (["--old", old, "--new", new, "--out", os.path.join(at, "merged"), app], os.path.join(at, "merged")),
            "learn": (["--learn", "kit", "--out", os.path.join(at, "kit.dat"), old, new], os.path.join(at, "kit.dat"))}


# learn needs something the data does not know
for d, n in ((old, "1"), (new, "2")):
    with open(os.path.join(d, "own.c"), "w") as f:
        f.write("".join(f"int own_gear_{i}(int teeth) {{ return teeth * {i} + {n}; }}\n" for i in range(20000)))
before = [tree(d) for d in (old, new, app)]
whole = {}
for name, (args, out) in jobs(work).items():
    r = run(*args)
    check(os.path.exists(out), name + ": " + r.stdout + r.stderr)
    whole[name] = tree(out)
    shutil.rmtree(out) if os.path.isdir(out) else os.remove(out)


def room(left):
    for n in ("fill",):
        if os.path.exists(os.path.join(small, n)):
            os.remove(os.path.join(small, n))
    free = shutil.disk_usage(small).free
    with open(os.path.join(small, "fill"), "wb") as f:
        try:
            f.write(b"x" * max(0, free - left))
            f.flush()
        except OSError:
            pass


full = 0
for left in (0, 4096, 20000, 100000, 400000, 1000000):
    for name, (args, out) in jobs(small).items():
        room(left)
        r = run(*args)
        if os.path.exists(out):
            check(r.returncode != 2 and tree(out) == whole[name], f"{name} with {left} bytes: not whole")
            shutil.rmtree(out) if os.path.isdir(out) else os.remove(out)
        else:
            full += 1
            check(r.returncode == 2, f"{name} with {left} bytes: exit {r.returncode}")
        check(not os.path.exists(out + ".part"), f"{name} with {left} bytes: .part is left")
# The list of accepted edits: the old one stays whole.
os.remove(os.path.join(small, "fill"))
shutil.copytree(os.path.join(app, "zlib"), os.path.join(small, "app"), ignore=shutil.ignore_patterns("contrib", "examples", "test", "doc", "own.c"))
lst = os.path.join(small, "app", "rscopied.accept")
note = "# " + "note " * 12000 + "\n"
open(lst, "w").write(note)
for left in (0, 4096, 30000):
    room(left)
    r = run("--accept", os.path.join(small, "app"))
    full += r.returncode == 2
    check(r.returncode == 2 and open(lst).read() == note or r.returncode == 0 and "inflate.c" in open(lst).read(), f"accept with {left} bytes: {r.stdout}{r.stderr}")
    check(not os.path.exists(lst + ".new"), "rscopied.accept.new is left")
    open(lst, "w").write(note) if r.returncode == 0 else None
check(full >= 6, f"only {full} runs hit the full disk")

left_over = stopped = 0
for name, (args, out) in jobs(work).items():
    t = time.time()
    run(*args)
    t = time.time() - t
    shutil.rmtree(out) if os.path.isdir(out) else os.remove(out)
    for i in range(25):
        p = subprocess.Popen([prog, "--data", data, *args], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        time.sleep(t * (0.3 + 0.8 * i / 25))
        stopped += p.poll() is None
        p.kill()
        p.wait()
        if os.path.exists(out):
            check(tree(out) == whole[name], name + ": stopped, and the result is not whole")
            shutil.rmtree(out) if os.path.isdir(out) else os.remove(out)
        if os.path.exists(out + ".part"):
            left_over += 1
            q = out + ".part"
            shutil.rmtree(q) if os.path.isdir(q) else os.remove(q)
check([tree(d) for d in (old, new, app)] == before, "project or releases changed")
print(f"{full} runs on a full disk, {stopped} of 50 stopped in the middle, .part left {left_over} times, {bad} failed")
sys.exit(bad > 0)

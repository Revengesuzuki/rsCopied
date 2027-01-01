// SPDX-License-Identifier: GPL-3.0-or-later
// Usage: rscopied-test PATH-OF-rscopied PATH-OF-rscopied-build PATH-OF-libraries.txt
// The second half makes a small library with a git history of its own, builds
// data from it and checks what rscopied says about pasted copies.
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <random>
#include <sstream>
#include <stdexcept>
#include <string>

#include "data.hpp"
#include "diff.hpp"
#include "merge.hpp"
#include "units.hpp"

#ifdef _WIN32
#define popen _popen
#define pclose _pclose
#else
#include <sys/wait.h>
#endif

namespace fs = std::filesystem;
using namespace rsc;

namespace {

int failures = 0;

void check(bool ok, const std::string& what) {
    if (ok) return;
    ++failures;
    std::cerr << "FAILED: " << what << "\n";
}

bool same_code(std::string_view a, std::string_view b) { return split_units(a).code == split_units(b).code; }

void test_units() {
    check(same_code("int f(int a){return a;}", "int f ( int a )\n{\n\treturn a;\n}\n"), "layout is ignored");
    check(same_code("int a; // one\nint b;", "int a;\r\n/* two\n lines */ int b;\r\n"), "comments and line ends are ignored");
    check(same_code("#define A 1\r// one\rint b;\r", "#define A 1\n// one\nint b;\n"), "line ends of old Macs");
    check(same_code("\xef\xbb\xbfint a;", "int a;"), "byte order mark is ignored");
    check(!same_code("int a;", "inta;"), "words stay apart");
    check(!same_code("a = b - -c;", "a = b --c;"), "operators stay apart");
    check(same_code("f( (a) );\nT<U<int> > x;", "f((a));\nT<U<int>> x;"), "blanks between brackets are ignored");
    check(!same_code("a = b & &c;", "a = b && c;"), "address-of stays apart");
    check(!same_code("s = \"a b\";", "s = \"ab\";"), "blanks in strings count");
    check(!same_code("s = \"//x\";", "s = \"//y\";"), "a string is not a comment");
    check(!same_code("s = \"\\\"//x\"; t;", "s = \"\\\"//y\"; t;"), "an escaped quote does not end a string");
    check(!same_code("s = R\"x(a\"//b)x\";", "s = R\"x(a\"//c)x\";"), "raw strings");
    check(!same_code("n = 1'000; //a\nx;", "n = 1'000; //a\ny;"), "digit separators do not open a character");
    check(!same_code("#define A (x)\n", "#define A(x)\n"), "macro with and without arguments");
    check(same_code("#  define A \\\n  1\n", "#define A 1\n"), "directives over several lines");
    check(same_code("x = 1; /* a // b */ y;", "x = 1; y;"), "a line comment inside a block comment");
    check(!same_code("a; // b \\\nc;\nd;", "a;\nc;\nd;"), "a line comment can go on");
    check(same_code("s = \"$Id: a.c,v 1.2 2001/02/03 joe Exp $\";", "s = \"$Id$\";"), "version control fills in keywords");
    check(same_code("s = \"@(#)$Revision: 1.2 $ x\";", "s = \"@(#)$Revision: 1.10 $ x\";"), "keywords inside a longer string");
    check(!same_code("s = \"$Id: a\"; t = \"$\";", "s = \"$Id: b\"; t = \"$\";"), "a keyword ends in its own string");
    check(!same_code("s = \"$HOME: a $\";", "s = \"$HOME: b $\";"), "other words between dollar signs");
    check(split_units("/* $Id: a.c 7 joe $ */ a;").text == split_units("/* $Id$ */ a;").text, "keywords in comments");
    // Blanks in assembly mean nothing, wherever a formatter puts them.
    check(same_code("__asm volatile( \" .ltorg\t\t\\n\" \"\tbx r14  \\n\" );", "__asm volatile(\" .ltorg \\n\"\" bx  r14\\n\");"),
          "blanks in assembly");
    check(same_code("#define F() asm(\"nop\\n\\t\" \"isb\")\n", "#define F() asm(\"nop \\n\" \"isb\")\n"), "a tab written as \\t");
    check(!same_code("asm(\"mov r0, r1\");", "asm(\"mov r0, r10\");"), "an edit in assembly");
    check(!same_code("asm(\"mov\" \"r0\");", "asm(\"mov \" \"r0\");"), "a missing blank in assembly");
    check(same_code("asm(\"ldr r0, [r1]\t\t\t\\n\\t\");", "asm(\"ldr r0, [r1]\t\"\n    \"\t\t\\n\\t\");"), "blanks in assembly cut in two");
    check(same_code("asm(\"ldr r0  \\n\");", "asm(\"ldr r0  \"\n    \"\\n\");"), "a cut before the end of a line in assembly");
    check(same_code("asm(\"mov   r0\");", "asm(\"mov \" \"  r0\");"), "blanks on both sides of a cut in assembly");
    check(!same_code("asm(\"nop\"); puts(\"a  b\");", "asm(\"nop\"); puts(\"a b\");"), "blanks in strings");
    // Formatters cut long strings in two, which means the same to a compiler.
    check(same_code("puts(\"one two\");", "puts(\n    \"one \" // half\n    \"two\");"), "a string in two parts");
    check(same_code("#define A \"one\" B \"two\"\n", "#define A \"o\" \"ne\" \\\n B \"two\"\n"), "strings in a macro");
    check(!same_code("puts(\"one\" \"two\");", "puts(\"one two\");"), "a blank between two parts");
    check(same_code("s = \"$Id: a.c,v 1.2 2001/02/03 joe Exp $ x\";", "s = \"$Id: a.c,v 1.2 \"\n    \"2001/02/03 joe Exp $ x\";"), "a filled-in keyword in two parts");
    check(!same_code("s = \"$HOME: a $\";", "s = \"$HOME: \" \"b $\";"), "other words between dollar signs in two parts");
    check(same_code("puts(L\"one two\", u8\"a\");", "puts(L\"one \"\n    L\"two\", u8\"a\");"), "a wide string in two parts");
    check(!same_code("puts(\"one\" L\"two\");", "puts(\"onetwo\");"), "a wide string after another one");
    check(!same_code("#define A L\"x\"\nL\"y\";", "#define A L\"xy\"\n"), "a wide string after a macro that ends with one");
    check(!same_code("puts(L\"\\x1\" L\"2\");", "puts(L\"\\x12\");"), "an escape sequence in a wide string");
    check(!same_code("puts(\"\\x1\" \"\" \"2\");", "puts(\"\\x12\");"), "an escape sequence before an empty part");
    check(!same_code("puts(\"a\" \"\\x1\" \"2\");", "puts(\"a\\x12\");"), "an escape sequence in the second part");
    check(!same_code("f(\"a\", \"b\");", "f(\"ab\");"), "two strings are not one");
    check(!same_code("s = \"\\x1\" \"2\";", "s = \"\\x12\";") && !same_code("s = \"\\1\" \"2\";", "s = \"\\12\";"),
          "the end of a number in a string");
    check(!same_code("s = \"a\" L\"b\";", "s = \"ab\";") && !same_code("s = R\"(a)\" \"b\";", "s = R\"(ab)\";"), "other kinds of strings");
    check(split_units("").units.empty() && split_units("// only\n").units.empty(), "nothing but comments");

    Source s = split_units("int a;\n\n#include <x.h>\nint b\n  = 2;\n");
    check(s.units.size() == 3, "three units");
    if (s.units.size() == 3) {
        check(s.units[0].line == 1 && s.units[1].line == 3 && s.units[2].line == 4 && s.units[2].last == 5, "unit lines");
        check(!s.units[0].include && s.units[1].include, "include directives are known");
    }
    // Damaged input must not hang or read past the end.
    for (std::string t : {"\"", "'", "/*", "R\"(", "R\"", "#", "\\", "#define A \\", "/", "\xef\xbb", "1'"})
        split_units(t);
}

// None of these may take longer the more of it there is than it takes to read it.
void test_long_files() {
    auto quick = [](const std::string& text, const char* what) {
        auto start = std::chrono::steady_clock::now();
        split_units(text);
        check(std::chrono::steady_clock::now() - start < std::chrono::seconds(8), what);
    };
    std::string hex = "const char* blob =\n", open, name = "#define " + std::string(2 << 20, 'A');
    for (int i = 0; i < 60000; ++i) hex += "\"0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef\"\n";
    quick(hex + ";\n", "a long string in many lines");
    for (int i = 0; i < 1 << 20; ++i) open += "R\"x(";
    quick(open, "raw strings without an end");
    open.clear();
    for (int i = 0; i < 1 << 20; ++i) open += "R\"";
    quick(open, "raw strings without a bracket");
    for (int i = 0; i < 1 << 20; ++i) name += " +";
    quick(name, "a macro with a long name");
    std::string ids = "s =", wide = "s =";
    for (int i = 0; i < 300000; ++i) ids += " \"$Id: \" \"a $\"", wide += " L\"x\" L\"a\"";
    quick(ids + ";", "many keywords in a long string");
    quick(wide + ";", "a long wide string");
}

void test_diff() {
    std::mt19937 rng(20261225);
    for (int round = 0; round < 400; ++round) {
        std::vector<std::uint64_t> a(rng() % 60), b;
        for (auto& x : a) x = rng() % 12;
        for (auto x : a) {
            if (rng() % 6 == 0) continue;
            b.push_back(rng() % 8 == 0 ? rng() % 12 : x);
            if (rng() % 9 == 0) b.push_back(rng() % 12);
        }
        std::vector<std::uint64_t> out;
        std::uint32_t at = 0;
        bool ordered = true;
        for (const Hunk& h : diff(a, b)) {
            ordered = ordered && h.a0 >= at && h.a1 >= h.a0 && h.b1 >= h.b0;
            out.insert(out.end(), a.begin() + at, a.begin() + h.a0);
            out.insert(out.end(), b.begin() + h.b0, b.begin() + h.b1);
            at = h.a1;
        }
        out.insert(out.end(), a.begin() + at, a.end());
        check(ordered && out == b, "a diff turns one side into the other");
    }
    // Large enough to need anchors.
    std::vector<std::uint64_t> a(5000), b;
    for (std::size_t i = 0; i < a.size(); ++i) a[i] = i * 7 + 1;
    b = a;
    b.erase(b.begin() + 10);
    b.insert(b.begin() + 4000, 3);
    b[2500] = 5;
    check(diff(a, b).size() == 3, "small edits in a long file stay small");
}

void test_versions() {
    VersionRule m{"a.h", "", {"A_MAJOR", "A_MINOR"}}, t{"*", "lib - v", {}};
    check(stated_version(m, "a.h", "#define A_MAJOR 2\n# define A_MINOR (3)\n") == "2.3", "version in macros");
    check(stated_version(m, "a.h", "#if A_MAJOR > 1\n#define A_MAJOR_X 9\n#define A_MAJOR 2\n").empty(), "one macro missing");
    check(stated_version(m, "b.h", "#define A_MAJOR 2\n#define A_MINOR 3\n").empty(), "another file");
    check(stated_version(t, "x.h", "/* lib - v1.16. free") == "1.16", "version in a heading");
    VersionRule said{"*", "* May 3, 2011", {"1.7"}};
    check(stated_version(said, "x.h", "/*\n * May 3, 2011, fixed\n") == "1.7", "version of a file with a certain date");
    check(stated_version(said, "x.h", "/*\n * May 4, 2011, fixed\n").empty(), "another date");
}

fs::path work;
std::string program, builder, recipes;

void write(const fs::path& p, const std::string& text) {
    fs::create_directories(p.parent_path());
    std::ofstream f(p, std::ios::binary);
    f << text;
    if (!f.flush()) throw std::runtime_error("cannot write " + p.string());
}

std::string read(const fs::path& p) {
    std::ifstream f(p, std::ios::binary);
    return {std::istreambuf_iterator<char>(f), {}};
}

struct Result {
    int code = -1;
    std::string out;
    bool has(const std::string& s) const { return out.find(s) != std::string::npos; }
};

Result run(const std::string& cmd) {
    Result r;
    std::string line = cmd + " 2>&1";
#ifdef _WIN32
    line = "\"" + line + "\""; // cmd.exe drops the outer pair of quotes
#endif
    std::FILE* p = popen(line.c_str(), "r");
    if (!p) throw std::runtime_error("cannot run " + cmd);
    char b[4096];
    for (std::size_t n; (n = std::fread(b, 1, sizeof b, p)) > 0;) r.out.append(b, n);
    r.code = pclose(p);
#ifndef _WIN32
    r.code = WIFEXITED(r.code) ? WEXITSTATUS(r.code) : -1;
#endif
    return r;
}

std::string q(const fs::path& p) { return "\"" + p.string() + "\""; }

void replace(std::string& s, const std::string& a, const std::string& b) {
    std::size_t p = s.find(a);
    if (p == std::string::npos) throw std::runtime_error("test text not found: " + a);
    s.replace(p, a.size(), b);
}

// A C file with n functions that share nothing with another tag.
std::string code(const std::string& tag, int n) {
    std::string s = "/* " + tag + " */\n#include <stdlib.h>\n#include \"tiny.h\"\n\n";
    for (int i = 0; i < n; ++i) {
        std::string k = std::to_string(i);
        s += "int " + tag + "_step_" + k + "(int value, int limit) {\n";
        s += "    int total_" + k + " = value * " + std::to_string(i * 37 + 11) + ";\n";
        s += "    if (total_" + k + " > limit) {\n";
        s += "        " + tag + "_report(\"step " + k + "\", total_" + k + ");\n";
        s += "        return limit;\n    }\n";
        s += "    return total_" + k + " + " + k + ";\n}\n\n";
    }
    return s;
}

// Marks off the middle of a file and makes its functions static.
std::string cut_marks(std::string s) {
    replace(s, "int core_step_3(", "// ----\nstatic int core_step_3(");
    for (int i = 4; i < 9; ++i) replace(s, "int core_step_" + std::to_string(i), "static int core_step_" + std::to_string(i));
    replace(s, "int core_step_9(", "// ----\nstatic int core_step_9(");
    return s;
}

std::string edit_of(std::string s) {
    replace(s, "value * 344", "value * 345");
    return s;
}

struct Upstream {
    fs::path dir;
    int minute = 0;

    void git(const std::string& args) {
        Result r = run("git -C " + q(dir) + " -c user.name=tester -c user.email=tester@example.invalid "
                       "-c commit.gpgsign=false -c tag.gpgsign=false -c core.autocrlf=false " + args);
        if (r.code != 0) throw std::runtime_error("git " + args + ": " + r.out);
    }
    void commit(const std::string& day) {
        std::string when = day + "T12:" + (minute < 10 ? "0" : "") + std::to_string(minute) + ":00Z";
        ++minute;
#ifdef _WIN32
        _putenv_s("GIT_COMMITTER_DATE", when.c_str());
#else
        setenv("GIT_COMMITTER_DATE", when.c_str(), 1);
#endif
        git("add -A");
        git("commit -q --allow-empty -m step --date " + when);
    }
};

std::string url_of(const fs::path& p) {
    std::string s = p.generic_string();
    return "file://" + std::string(s[0] == '/' ? "" : "/") + s;
}

fs::path project(const std::string& name) { return work / "projects" / name; }

Result scan(const fs::path& project, const std::string& more = "") {
    return run(q(program) + " --data " + q(work / "tiny.dat") + " " + more + " " + q(project));
}

std::string joined(const std::vector<std::string>& lines) {
    std::string s;
    for (const std::string& l : lines) s += l + "\n";
    return s;
}

// The same result as "git merge-file", conflict marks included.
void test_merge() {
    std::mt19937 rng(20261231);
    int next = 0, clean = 0, marked = 0;
    auto fresh = [&] { return rng() % 9 == 0 ? std::string("}") : "line " + std::to_string(next++) + ";"; };
    auto edited = [&](const std::vector<std::string>& from, unsigned rare) {
        std::vector<std::string> to;
        for (const std::string& l : from) {
            const unsigned what = rng() % rare;
            if (what == 0) continue;
            if (what == 1) to.push_back(fresh());
            else to.push_back(l);
            if (what == 2) to.push_back(fresh());
        }
        return to;
    };
    for (int round = 0; round < 150; ++round) {
        std::vector<std::string> base, mine, theirs;
        for (unsigned i = rng() % 60 + 1; i > 0; --i) base.push_back("line " + std::to_string(next++) + ";");
        mine = edited(base, 40);
        theirs = edited(base, 25);
        // Sometimes both have the same change.
        if (round % 3 == 0 && !mine.empty() && !theirs.empty() && !base.empty()) {
            const std::string both = "both " + std::to_string(next++) + ";";
            for (auto* v : {&mine, &theirs})
                if (auto at = std::find(v->begin(), v->end(), base[base.size() / 2]); at != v->end()) *at = both;
        }
        write(work / "merge/base", joined(base));
        write(work / "merge/mine", joined(mine));
        write(work / "merge/theirs", joined(theirs));
        // Into a file, because Windows changes the line ends of what a program prints.
        Result r = run("git merge-file -q -L yours -L base -L 2.0 " + q(work / "merge/mine") + " " + q(work / "merge/base") + " " + q(work / "merge/theirs"));
        Merged m = merge_lines(joined(base), joined(mine), joined(theirs), "yours", "2.0");
        const int conflicts = static_cast<int>(std::count_if(m.parts.begin(), m.parts.end(), [](const MergePart& p) { return p.kind == MergePart::conflict; }));
        if (m.text != read(work / "merge/mine")) std::cerr << "BASE\n" << joined(base) << "MINE\n" << joined(mine) << "THEIRS\n" << joined(theirs) << "GIT\n" << read(work / "merge/mine") << "WE\n" << m.text;
        check(m.text == read(work / "merge/mine"), "a merge as git does it, round " + std::to_string(round));
        check(conflicts == r.code, "as many conflicts as git counts, round " + std::to_string(round));
        ++(conflicts ? marked : clean);
    }
    check(clean > 20 && marked > 20, "merges of both kinds were tried: " + std::to_string(clean) + " and " + std::to_string(marked));

    const std::string base = "a;\nb;\nc;\nd;\ne;\nf;\ng;\n";
    auto with = [&](const std::string& from, const std::string& to) {
        std::string s = base;
        replace(s, from, to);
        return s;
    };
    Merged m = merge_lines(base, with("b;", "B;"), with("f;", "F;"), "yours", "2.0");
    check(m.text == "a;\nB;\nc;\nd;\ne;\nF;\ng;\n" && m.parts.size() == 1 && m.parts[0].kind == MergePart::carried && m.parts[0].line == 2 && m.parts[0].mine == 2,
          "an edit is carried over");
    m = merge_lines(base, with("b;", "B;"), with("b;", "B;"), "yours", "2.0");
    check(m.text == with("b;", "B;") && m.parts.size() == 1 && m.parts[0].kind == MergePart::theirs_too, "upstream has the edit too");
    m = merge_lines(base, with("b;\n", ""), base, "yours", "2.0");
    check(m.text == with("b;\n", "") && m.parts.size() == 1 && m.parts[0].line == 2, "a line taken out");
    m = merge_lines(base, with("b;", "my_own_line_here;"), "my_own_line_here;\n" + base, "yours", "2.0");
    check(m.parts.size() == 1 && m.parts[0].twice, "an edit that upstream has in another place");

    // Line ends are those of the project, and none is made up.
    std::string dos;
    for (char c : with("b;", "B;")) dos += c == '\n' ? "\r\n" : std::string(1, c);
    m = merge_lines(base, dos, with("f;", "F;"), "yours", "2.0");
    check(m.text == "a;\r\nB;\r\nc;\r\nd;\r\ne;\r\nF;\r\ng;\r\n" && m.parts.size() == 1, "line ends of Windows in the project");
    m = merge_lines(dos, base, dos, "yours", "2.0");
    check(m.text == base && m.parts.size() == 1, "line ends of Windows in the releases");
    m = merge_lines(base, with("b;", "B;"), "a;\nb;\nc;\nd;\ne;\nf;\ng;", "yours", "2.0");
    check(m.text == "a;\nB;\nc;\nd;\ne;\nf;\ng;", "no line end at the end");
    m = merge_lines(base, with("g;\n", "G;"), with("g;", "H;"), "yours", "2.0");
    check(m.text == "a;\nb;\nc;\nd;\ne;\nf;\n<<<<<<< yours\nG;\n=======\nH;\n>>>>>>> 2.0\n", "a conflict in a last line without an end: " + m.text);

    // In code, what a formatter does to the blanks is no edit.
    const std::string plain = "int f(int a) {\n    return a+1; // one\n}\n#define A (x)\nputs(\"a  b\");\n";
    auto formatted = [&](const std::string& from, const std::string& to) {
        std::string s = "int f( int a ) {\n\treturn a + 1; // one\n}\n#define A   (x)\nputs( \"a  b\" );\n";
        if (!from.empty()) replace(s, from, to);
        return s;
    };
    const std::string braces = "int f(int a)\n{\n    if (a)\n    {\n        g(a);\n    }\n    return 7;\n}\n";
    std::string moved = "int f(int a) {\n    if (a) {\n        g(a);\n    }\n    return 8;\n}\n", newer = braces;
    replace(newer, "g(a)", "h(a)");
    m = merge_lines(braces, moved, newer, "yours", "2.0", true);
    check(m.text == "int f(int a)\n{\n    if (a)\n    {\n        h(a);\n    }\n    return 8;\n}\n" && m.parts.size() == 1 && m.parts[0].mine == 5 && m.parts[0].line == 7,
          "brackets on other lines are no edit: " + m.text);
    std::string later = plain;
    replace(later, "a+1", "a+2");
    m = merge_lines(plain, formatted("", ""), later, "yours", "2.0", true);
    check(m.text == later && m.parts.empty() && m.layout == 4, "blanks in code are no edit: " + m.text);
    check(merge_lines(plain, formatted("", ""), later, "yours", "2.0").parts.size() > 1, "elsewhere they are");
    m = merge_lines(plain, formatted("a  b", "a b"), later, "yours", "2.0", true);
    check(m.parts.size() == 1 && m.text.find("a b") != std::string::npos, "blanks in a string are");
    m = merge_lines(plain, formatted("A   (x)", "A(x)"), later, "yours", "2.0", true);
    check(m.parts.size() == 1 && m.text.find("A(x)") != std::string::npos, "blanks after the name of a macro are");
    m = merge_lines("s = \"a\\\n  b c\";\nint x;\n", "s = \"a\\\n b c\";\nint x;\n", "s = \"a\\\n  b c\";\nint y;\n", "yours", "2.0", true);
    check(m.text == "s = \"a\\\n b c\";\nint y;\n" || m.parts.size() == 1, "blanks in a string over two lines: " + m.text);

    for (std::string t : {"", "\n", "\r", "\r\n", "\n\r", "a", "a\r"}) {
        check(merge_lines(t, t, t, "a", "b").text == t, "nothing to merge");
        merge_lines(t, t, base, "a", "b");
        merge_lines(t, base, dos, "a", "b");
        merge_lines(base, dos, t, "a", "b");
    }
}

void test_copies() {
    // The library: 1.0, 1.1, a side branch merged by hand, 1.2, then a commit
    // nobody released.
    Upstream up{work / "upstream"};
    fs::create_directories(up.dir);
    up.git("init -q -b main");
    // It used to number its releases differently.
    write(up.dir / "README", "tiny\n");
    up.commit("2019-12-01");
    up.git("tag r7");
    std::string first = run("git -C " + q(up.dir) + " rev-parse HEAD").out;
    first.resize(first.find_last_not_of("\r\n") + 1);
    const std::string header = "#ifndef TINY_H\n#define TINY_H\n#define TINY_VERSION \"1.0\"\n"
                               "int core_step_1(int value, int limit);\nint core_step_2(int value, int limit);\n"
                               "int extra_step_1(int value, int limit);\n#include <unistd.h>\n#endif\n";
    std::string h = header, core = cut_marks(code("core", 12)), extra = code("extra", 9);
    std::string config = "#ifndef TINY_CONFIG_H\n#define TINY_CONFIG_H\n#define TINY_LIMIT_BYTES @LIMIT@\n";
    for (int i = 0; i < 9; ++i) config += "#define TINY_OPTION_" + std::to_string(i) + "_ENABLED 1\n";
    config += "#endif\n";
    write(up.dir / "tiny_config.h.in", config);
    write(up.dir / "old/tiny.h", h);
    write(up.dir / "old/core.c", core);
    write(up.dir / "old/extra.c", extra);
    std::string rows, keys = code("keys", 12);
    for (int i = 0; i < 400; ++i) rows += "    { 0x" + std::to_string(1000 + i * 7) + ", 0x" + std::to_string(20000 + i * 3) + " },\n";
    keys += "static const unsigned short key_names[400][2] = {\n" + rows + "};\n";
    write(up.dir / "keys.c", keys);
    const std::string table = "const int table[][2] = {\n" + rows + "};\n";
    write(up.dir / "table.c", table);
    // It ships a digest that everybody uses, once as a file, once in its big one.
    std::string digest = code("digest", 16);
    for (std::size_t p = 0; (p = digest.find("total_", p)) != std::string::npos;) digest.replace(p, 6, "sum_");
    write(up.dir / "digest.c", digest);
    write(up.dir / "big.c", code("big", 14) + digest);
    std::string grown = "#define GROWN_VERSION \"1.0\"\n" + code("grown", 9);
    write(up.dir / "grown.c", grown);
    // A second library has the same file, next to many that are close to it.
    std::string twin = code("twin", 12);
    for (std::size_t p = 0; (p = twin.find("total_", p)) != std::string::npos;) twin.replace(p, 6, "pair_");
    write(up.dir / "twin.c", twin);
    up.commit("2020-01-10");
    up.git("tag v1.0");

    fs::remove_all(up.dir / "old");
    replace(h, "1.0", "1.1");
    replace(core, "return limit;", "return limit - 1;");
    const std::string h11 = h, core11 = core, extra11 = extra;
    write(up.dir / "tiny.h", h);
    write(up.dir / "core.c", core);
    write(up.dir / "extra.c", extra);
    std::string lock = "#pragma once\nclass guard_of_lock {\npublic:\n    explicit guard_of_lock(lock& l) : held_(l) { held_.lock(); }\n"
                       "    ~guard_of_lock() { held_.unlock(); }\nprivate:\n    guard_of_lock(const guard_of_lock&);\n    lock& held_;\n};\n";
    write(up.dir / "lock.h", lock);
    up.commit("2020-06-10");
    up.git("tag v1.1");

    up.git("checkout -q -b side");
    replace(extra, "value * 11", "value * 12");
    write(up.dir / "extra.c", extra);
    up.commit("2020-07-01");
    up.git("checkout -q main");
    std::string ours = extra11;
    replace(ours, "return total_8 + 8;", "return total_8 + 9;");
    write(up.dir / "extra.c", ours);
    up.commit("2020-07-02");
    up.git("merge -q -s ours --no-commit side");
    std::string merged = extra;
    replace(merged, "return total_8 + 8;", "return total_8 + 9;");
    write(up.dir / "extra.c", merged);
    up.commit("2020-07-03");

    replace(h, "1.1", "1.2");
    replace(core, "    int total_5 = value * 196;\n", "    if (value < 0) return core_refuse(value);\n    int total_5 = value * 196;\n");
    replace(core, "return total_10 + 10;", "return total_10 + 20;");
    replace(core, "return total_11 + 11;", "return total_11 + 21;");
    write(up.dir / "tiny.h", h);
    write(up.dir / "core.c", core);
    replace(grown, "1.0", "1.2");
    grown += code("later", 4);
    write(up.dir / "grown.c", grown);
    up.commit("2021-02-01");
    up.git("tag v1.2");
    up.git("tag not-a-release");

    std::string next = core;
    replace(next, "core_report(\"step 7\", total_7);", "core_warn(\"step 7\", total_7);");
    write(up.dir / "core.c", next);
    up.commit("2021-05-05");

    // Only a download of 1.1 has what the build made.
    const std::string words = code("words", 9);
    write(work / "download/words.c", words);
    // An archive with everything in one folder.
    const std::string boxed = code("boxed", 9);
    write(work / "box/tiny-1.1/boxed.c", boxed);
    Result t = run("cmake -E chdir " + q(work / "box") + " cmake -E tar cf " + q(work / "download/tiny.tar") + " tiny-1.1");
    check(t.code == 0, "an archive for the test: " + t.out);
    // A release from before the history in Git.
    std::string first_box = boxed;
    replace(first_box, "value * 48;", "value * 46;");
    write(work / "box/tiny-0.5/boxed.c", first_box);
    t = run("cmake -E chdir " + q(work / "box") + " cmake -E tar cf " + q(work / "download/first.tar") + " tiny-0.5");
    check(t.code == 0, "another archive for the test: " + t.out);
    write(work / "recipes/archives/tiny.txt", "0.5 2018-01-05 " + url_of(work / "download/first.tar") + "\n1.1 2020-06-10 " +
                                                  url_of(work / "download/words.c") + "\n1.1 2020-06-10 " +
                                                  url_of(work / "download/tiny.tar") + "\n");
    // Ports for other systems live in a repository of their own.
    Upstream ports{work / "ports"};
    const std::string port = code("port", 9);
    write(ports.dir / "ports/port.c", port);
    ports.git("init -q -b main");
    ports.commit("2020-03-01");

    // Another library ships core.c with an edit of its own.
    Upstream fan{work / "fan"};
    std::string fanned = core11;
    replace(fanned, "value * 48;", "value * 47;");
    write(fan.dir / "vendor/core.c", fanned);
    write(fan.dir / "fan.c", "#define FAN_VERSION \"1.0\"\n" + code("fan", 9));
    // Its first version is older than the repository. Only copies of it are left, and it has no releases.
    std::string old_fan = "#define FAN_VERSION \"0.9\"\n" + code("fan", 9);
    replace(old_fan, "total_8 + 8;", "total_8 + 7;");
    write(work / "recipes/old/fan-0.9/fan.c", old_fan);
    // Part of its loader comes from the header of a third project.
    std::string signals, loader;
    for (int i = 0; i < 60; ++i) signals += "typedef void (*signal_" + std::to_string(i) + "_type)(int, unsigned);\n";
    for (int i = 0; i < 25; ++i) loader += "extern signal_" + std::to_string(i) + "_type load_signal_" + std::to_string(i) + ";\n";
    loader = signals + loader;
    write(fan.dir / "loader.c", loader);
    write(work / "download/signal.h", signals);
    write(work / "recipes/archives/fan.txt",
          "- 2019-04-05 old/fan-0.9\n- 2019-05-06 " + url_of(work / "download/signal.h") + "\n");
    for (int i = 0; i < 20; ++i) write(fan.dir / ("twin" + std::to_string(i) + ".c"), twin + code("more" + std::to_string(i), 1));
    write(fan.dir / "twin.c", twin);
    // The commit that raises the version of this file changes nothing else in it.
    const std::string noted = code("noted", 10);
    write(fan.dir / "noted.c", "// noted - v0.9\n" + code("noted", 8));
    fan.git("init -q -b main");
    fan.commit("2022-03-01");
    write(fan.dir / "noted.c", "// noted - v1.0\n" + noted);
    fan.commit("2022-03-02");
    write(fan.dir / "noted.c", "// noted - v1.1\n" + noted);
    fan.commit("2022-04-01");

    // A fork that is known by the one file it changed.
    std::string spun = core11;
    replace(spun, "value * 48;", "value * 50;");
    write(work / "download/spin/core.c", spun);
    write(work / "recipes/archives/spin.txt",
          "3.0 2022-06-01 " + url_of(work / "download/spin/core.c") + "\n3.1 2022-07-01 =3.0\n");

    std::string url = url_of(up.dir);
    write(work / "recipes/libraries.txt",
          "# test\nlibrary tiny\nhome " + url + "\ngit " + url +
              "\ntags ^(?:v(\\d.*)|(r\\d+))$\nrelease r8 " + first + "\nimport-day 2019-12-01\narchives tiny.txt\nfiles ^(old/|sub/)?(core|extra|lock|keys|table|tiny|tiny_config|words|big|grown|boxed|twin|ports/port)\\.[ch](\\.in)?$\nmap ^old/(.*)$ => $1\nmap ^words => sub/words\nmap ^ports/ => contrib/ports/\narchive-map ^boxed => sub/boxed\nbuilt ^sub/words\nborrowed ^digest\\.c$\n"
              "configure core.c #include <stdlib.h> => #include <malloc.h>\nconfigure core.c  => #define CORE_HAVE_LIMITS\n"
              "version tiny.h define TINY_VERSION\nversion grown.c define GROWN_VERSION\nbrowse https://example.invalid/{tag}/{path}\n"
              "join release/tiny.c\n  line #include \"tiny.h\"\n  part core.c\n  part extra.c\n  drop #include \"tiny.h\"\n"
              "join both/pair.c\n  show core.c\n  line #define TINY_PAIR 1\n  maybe config.c\n  maybe core.c\n  part extra.c\n"
              "join split/half.c\n  border // ----\n  erase \"static \"\n  line #include \"tiny.h\"\n  inside core.c\n"
              "git " + url_of(ports.dir) + "\nbrowse https://ports.example.invalid/{tag}/{path}\n"
              "library fan\nhome x\ngit " + url_of(fan.dir) + "\nfiles ^(vendor/core|fan|loader|noted|twin\\d*)\\.c$\ntheirs ^vendor/\nborrowed ^signal\\.h$\narchives fan.txt\nversion fan.c define FAN_VERSION\nversion noted.c after noted - v\nbrowse x/{path}\n"
              "library spin\nhome x\noverlay\narchives spin.txt\nurl-path /(spin/.*)$\nfiles ^spin/core\\.c$\nbrowse x/{path}\n");
    Result b = run(q(builder) + " --recipes " + q(work / "recipes/libraries.txt") + " --cache " + q(work / "cache") +
                   " --out " + q(work / "tiny.dat"));
    check(b.code == 0, "the data builds: " + b.out);

    // Every stored version comes back unit for unit.
    Data d = read_data(read(work / "tiny.dat"));
    const Library& lib = d.libraries.at(0);
    check(lib.releases.size() == 6, "only version tags, named commits and downloads are releases");
    check(lib.releases.at(1).label == "r7" && !lib.releases.at(1).day && lib.releases.at(2).label == "r8" &&
              !lib.releases.at(2).day && lib.releases.at(3).day,
          "a release from an import day has no date");
    for (const UpstreamFile& f : lib.files)
        lib.each_version(f, [&](std::uint32_t v, const std::vector<std::uint32_t>& seq) {
            check(lib.version_units(f, v) == seq, "a version reads the same both ways");
            if (f.path == "core.c" && f.versions[v].code == split_units(next).code) {
                std::vector<std::uint64_t> want, got;
                for (const Unit& u : split_units(next).units) want.push_back(u.hash);
                for (std::uint32_t u : seq) got.push_back(lib.units[u]);
                check(want == got, "stored units match the source");
            }
        });

    Result r;

    write(project("plain") / "lib/tiny/tiny.h", h11);
    write(project("plain") / "lib/tiny/core.c", core11);
    write(project("plain") / "lib/tiny/extra.c", extra11);
    r = scan(project("plain"));
    check(r.code == 0 && r.has("lib/tiny: tiny 1.1 (2020-06-10)") && r.has("3 as upstream"), "plain copy: " + r.out);
    check(r.has("1 later release, latest 1.2"), "later releases are counted: " + r.out);

    // The file has moved since 1.0. The link must go where it was then.
    std::string old = cut_marks(code("core", 12));
    replace(old, "value * 11;", "value * 13;");
    write(project("moved") / "core.c", old);
    r = scan(project("moved"));
    check(r.code == 1 && r.has("https://example.invalid/v1.0/old/core.c"), "link to an old path: " + r.out);
    write(project("moved") / "core.c", edit_of(core11));
    r = scan(project("moved"));
    check(r.code == 1 && r.has("https://example.invalid/v1.1/core.c"), "link to the new path: " + r.out);

    // Both libraries have this file. The one that comes first in the list keeps it.
    write(project("twin") / "twin.c", twin);
    r = scan(project("twin"));
    check(r.code == 0 && r.has(".: tiny 1.0"), "a file that two libraries have: " + r.out);

    // Everybody writes a class of six lines the same way.
    replace(lock, "    guard_of_lock(const guard_of_lock&);\n", "    guard_of_lock(const guard_of_lock&) = delete;\n");
    write(project("alone") / "lock.h", lock);
    r = scan(project("alone"));
    check(r.code == 0 && r.has("no library copy found"), "a few similar lines are not a copy: " + r.out);
    write(project("alone") / "core.c", core11);
    r = scan(project("alone"));
    check(r.code == 1 && r.has("lock.h: changed"), "but they are next to the rest of the library: " + r.out);

    // Two projects can have the same table of numbers without one being a copy.
    std::string decoder = "#include \"unicode.h\"\n";
    for (int i = 0; i < 12; ++i)
        decoder += "long decode_" + std::to_string(i) + "(const char* text, unsigned at) {\n    return text[at] ^ mask_" + std::to_string(i) + "(at);\n}\n";
    write(project("table") / "unicode.c", decoder + "static const unsigned short unicode_table[][2] = {\n" + rows + "};\n");
    r = scan(project("table"));
    check(r.code == 0 && r.has("no library copy found"), "a shared table of numbers is not a copy: " + r.out);
    write(project("numbers") / "table.c", table);
    r = scan(project("numbers"));
    check(r.code == 0 && r.has("1 as upstream"), "a file of numbers under its own name: " + r.out);
    std::string checksum = decoder;
    for (int i = 0; i < 300; ++i)
        checksum += "long checksum_" + std::to_string(i) + "(const char* text) {\n    return text[" + std::to_string(i) + "] ^ sum_of(text);\n}\n";
    write(project("checksum") / "table.c", checksum + table);
    r = scan(project("checksum"), "--all");
    check(r.code == 0 && !r.has("holds tiny code"), "the same table in another file of that name: " + r.out);
    std::string other_key = keys;
    replace(other_key, "{ 0x1007, 0x20003 }", "{ 0x1007, 0x20004 }");
    write(project("table") / "unicode.c", other_key);
    r = scan(project("table"));
    check(r.code == 1 && r.has("unicode.c: changed"), "an edited number in a renamed copy: " + r.out);

    // Both the library and this project took the digest from somebody else.
    std::string ours_too = "#include \"wrapper.h\"\nstatic int wrapper_ready = 0;\n" + digest;
    write(project("borrowed") / "wrapper.c", ours_too);
    write(project("borrowed") / "digest.c", digest);
    r = scan(project("borrowed"), "--all");
    check(r.code == 0 && r.has("no library copy found") && !r.has("holds tiny code"), "code from a third place: " + r.out);
    write(project("borrowed") / "big.c", edit_of(code("big", 14)) + digest);
    r = scan(project("borrowed"));
    check(r.code == 1 && r.has("1 library copy found, 1 changed file"), "the library's own file with that code: " + r.out);
    write(project("signals") / "signal.h", signals);
    r = scan(project("signals"), "--all");
    check(r.code == 0 && !r.has("holds fan code"), "code a download names as somebody else's: " + r.out);
    write(project("signals") / "loader.c", loader + "extern signal_1_type load_signal_again;\n");
    r = scan(project("signals"));
    check(r.code == 1 && r.has("loader.c: changed"), "the library's file made from it: " + r.out);

    // A formatter, Windows line ends and stripped comments change no code.
    std::string pretty = core11;
    for (std::size_t p = 0; (p = pretty.find(") {\n", p)) != std::string::npos;) pretty.replace(p, 4, ")\n{\n");
    for (std::size_t p = 0; (p = pretty.find("    ", p)) != std::string::npos; ++p) pretty.replace(p, 4, "\t");
    for (std::size_t p = 0; (p = pretty.find('\n', p)) != std::string::npos; p += 2) pretty.replace(p, 1, "\r\n");
    replace(pretty, "/* core */", "// formatted");
    write(project("pretty") / "core.cpp", pretty);
    r = scan(project("pretty"));
    check(r.code == 0 && r.has("1 with other comments"), "formatted copy: " + r.out);

    // A header that upstream fills in from tiny.h.in is not a local change.
    std::string made = config;
    replace(made, "@LIMIT@", "4096");
    write(project("template") / "tiny_config.h", made);
    r = scan(project("template"));
    check(r.code == 0 && r.has("1 made by the build"), "a generated header: " + r.out);

    write(project("boxed") / "sub/boxed.c", boxed);
    write(project("boxed") / "sub/words.c", words);
    r = scan(project("boxed"));
    check(r.code == 0 && r.has("sub: tiny 1.1 (2020-06-10)") && r.has("2 as upstream"), "files from downloads: " + r.out);
    replace(first_box, "value * 122;", "value * 121;");
    write(project("first") / "boxed.c", first_box);
    r = scan(project("first"));
    check(r.code == 1 && r.has("tiny 0.5 (2018-01-05)") && r.has("upstream: " + url_of(work / "download/first.tar") + "\n"),
          "a release that is only a download: " + r.out);

    // An edit by the other library is no edit of that library.
    write(project("fan") / "vendor/core.c", fanned);
    r = scan(project("fan"));
    check(r.code == 0 && r.has("vendor: fan ") && r.has("1 as upstream"), "a file with the other library's edit: " + r.out);
    write(project("fan") / "vendor/core.c", edit_of(fanned));
    r = scan(project("fan"));
    check(r.code == 1 && r.has("vendor: tiny 1.1") && r.has("core.c: changed, compared with 1.1"), "with one more edit: " + r.out);
    write(project("fan") / "vendor/core.c", core11);
    r = scan(project("fan"));
    check(r.code == 0 && r.has("vendor: tiny 1.1"), "without any edit: " + r.out);

    write(project("kept") / "fan.c", old_fan);
    r = scan(project("kept"));
    check(r.code == 0 && r.has(".: fan 0.9\n") && r.has("1 as upstream"), "a version from before the repository: " + r.out);
    replace(old_fan, "value * 307", "value * 308");
    write(project("kept") / "fan.c", old_fan);
    r = scan(project("kept"));
    check(r.code == 1 && r.has("fan.c: changed, compared with 0.9\n") && r.has("/data/old/fan-0.9/fan.c\n"),
          "an edit in a version from before the repository: " + r.out);

    std::string other_port = port;
    replace(other_port, "value * 307", "value * 308");
    write(project("port") / "port.c", other_port);
    r = scan(project("port"));
    std::string at = "https://ports.example.invalid/" + run("git -C " + q(ports.dir) + " rev-parse HEAD").out.substr(0, 10);
    check(r.code == 1 && r.has(at + "/ports/port.c"), "link into the second repository: " + r.out);

    // Every build makes this one a little different. Next to the other files it
    // is part of the same copy, wherever upstream has it.
    std::string built = words;
    replace(built, "value * 307", "value * 308");
    write(project("built") / "sub/words.c", built);
    write(project("built") / "sub/core.c", core11);
    write(project("built") / "sub/tiny.h", h11);
    r = scan(project("built"));
    check(r.code == 0 && r.has("sub: tiny 1.1 (2020-06-10)") && r.has("3 files: 2 as upstream, 1 made by the build"),
          "a file the build makes: " + r.out);

    // Upstream's configure step has changed two lines, then somebody a third.
    std::string set = core11;
    replace(set, "#include <stdlib.h>\n", "#define CORE_HAVE_LIMITS\n#include <malloc.h>\n");
    write(project("configured") / "core.c", set);
    r = scan(project("configured"));
    check(r.code == 0 && r.has("1 made by the build"), "lines the configure step changes: " + r.out);
    write(project("configured") / "core.c", edit_of(set));
    r = scan(project("configured"));
    check(r.code == 1 && r.has("replaced  int total_9 = value * 345;") && !r.has("malloc.h"), "an edit in a configured file: " + r.out);

    // Upstream code between releases is not a local change.
    write(project("snapshot") / "tiny.h", h);
    write(project("snapshot") / "core.c", next);
    r = scan(project("snapshot"));
    check(r.code == 0 && r.has("tiny 1.2, unreleased code of 2021-05-05 (commit ") && r.has("2 as upstream"), "unreleased upstream code: " + r.out);

    // From before the first known release: its differences may all be upstream's.
    std::string h09 = header, core09 = cut_marks(code("core", 12));
    replace(h09, "1.0", "0.9");
    replace(core09, "value * 344", "value * 343");
    write(project("old") / "tiny.h", h09);
    write(project("old") / "core.c", core09);
    write(project("old") / "extra.c", code("extra", 9));
    r = scan(project("old"));
    check(r.code == 0 && r.has(".: tiny older than 1.0\n") && r.has("3 files: 1 as upstream, 2 too old to compare"),
          "a copy older than the data: " + r.out);
    check(r.has("tiny.h: states version 0.9, older than any known (1.0)") &&
              r.has("core.c: looks older than any known version, like the files next to it") && r.has("3 later releases, latest 1.2"),
          "why it is too old: " + r.out);
    r = scan(project("old"), "--json");
    check(r.has("\"state\":\"older\"") && r.has("\"version\":\"older than 1.0\""), "json of an old copy: " + r.out);
    r = scan(project("old"), "--github");
    check(r.code == 0 && r.has("::warning file=tiny.h,title=rsCopied::tiny: states version 0.9"), "warning for an old copy: " + r.out);

    // So old that little of it is left in the first one known.
    write(project("ancient") / "grown.c", "#define GROWN_VERSION \"0.3\"\n" + code("grown", 2) + code("early", 20));
    r = scan(project("ancient"));
    check(r.code == 0 && r.has(".: tiny older than 1.0\n"), "a very old copy: " + r.out);

    // And after the last one.
    std::string h13 = h, core13 = next;
    replace(h13, "1.2", "1.3");
    replace(h13, "#endif\n", "int extra_step_2(int value, int limit);\n#endif\n");
    replace(core13, "value * 344", "value * 343");
    write(project("new") / "tiny.h", h13);
    write(project("new") / "core.c", core13);
    r = scan(project("new"));
    check(r.code == 0 && r.has(".: tiny newer than 1.2\n") && r.has("tiny.h: states version 1.3, newer than any known (1.2)") &&
              r.has("0 changed files, 2 too new to compare"),
          "a copy newer than the data: " + r.out);
    // A version that is only in a comment is a known one too.
    for (std::string v : {"1.0", "1.1"}) {
        write(project("noted") / "noted.c", "// noted - v" + v + "\n" + edit_of(noted));
        r = scan(project("noted"));
        check(r.code == 1 && r.has("noted.c: changed, compared with 1.1"), "an edit in a file that says " + v + ": " + r.out);
    }
    write(project("noted") / "noted.c", "// noted - v1.2\n" + edit_of(noted));
    r = scan(project("noted"));
    check(r.code == 0 && r.has("noted.c: states version 1.2, newer than any known (1.1)"), "a later version in a comment: " + r.out);
    // Next to the same core.c, a known header proves nothing about it.
    write(project("new") / "tiny.h", h);
    r = scan(project("new"));
    check(r.code == 1 && r.has("core.c: changed"), "an edit next to a known header: " + r.out);
    // A fork that starts to count again, or that marks its version, is an edit.
    for (std::string v : {"0.1", "1.3-ours"}) {
        std::string fork = grown;
        replace(fork, "1.2", v);
        write(project("fork") / "grown.c", fork);
        r = scan(project("fork"));
        check(r.code == 1 && r.has("grown.c: changed, compared with 1.2"), "a fork with version " + v + ": " + r.out);
    }

    auto joined = [&](std::string a, std::string b) {
        replace(a, "#include \"tiny.h\"\n", "");
        replace(b, "#include \"tiny.h\"\n", "");
        return "#include \"tiny.h\"\n" + a + b;
    };
    write(project("joined") / "tiny.c", joined(next, merged));
    r = scan(project("joined"));
    check(r.code == 0 && r.has("1 as upstream"), "generated file of an unreleased commit: " + r.out);

    // One of its optional parts has never existed.
    std::string pair = "#define TINY_PAIR 1\n" + core11 + extra11;
    write(project("pair") / "pair.c", pair);
    r = scan(project("pair"));
    check(r.code == 0 && r.has("1 as upstream"), "a joined file with a part missing: " + r.out);
    replace(pair, "value * 344", "value * 345");
    write(project("pair") / "pair.c", pair);
    r = scan(project("pair"));
    check(r.code == 1 && r.has("https://example.invalid/v1.1/core.c"), "link of a joined file: " + r.out);

    // Upstream's own script cut this one out of core.c.
    std::string half = core11.substr(core11.find("int core_step_3"));
    half = "#include \"tiny.h\"\n" + half.substr(0, half.find("static int core_step_9")) ;
    for (std::size_t p; (p = half.find("static ")) != std::string::npos;) half.erase(p, 7);
    half.erase(half.find("// ----"));
    write(project("split") / "half.cpp", half);
    r = scan(project("split"), "--all");
    check(r.code == 0 && r.has("1 as upstream"), "a file upstream splits by script: " + r.out);

    write(project("merge") / "extra.c", merged);
    r = scan(project("merge"));
    check(r.code == 0 && r.has("1 as upstream"), "code that only a merge produced: " + r.out);

    std::string edit = core11;
    replace(edit, "value * 344", "value * 345");
    std::size_t line = 1 + std::count(edit.begin(), edit.begin() + edit.find("value * 345"), '\n');
    write(project("edit") / "core.c", edit);
    write(project("edit") / "extra.c", extra11);
    r = scan(project("edit"));
    check(r.code == 1 && r.has("core.c: changed, compared with 1.1") && r.has("    " + std::to_string(line) + ": replaced"),
          "one edited line: " + r.out);
    check(r.has("https://example.invalid/v1.1/core.c") && r.has("1 changed file"), "the upstream file is named: " + r.out);

    write(project("overlay") / "core.c", spun);
    write(project("overlay") / "extra.c", extra11);
    write(project("overlay") / "tiny.h", h11);
    for (const char* f : {"keys.c", "table.c", "big.c", "lock.h"}) write(project("overlay") / f, read(up.dir / f));
    r = scan(project("overlay"));
    check(r.code == 0 && r.has("spin 3.0 (2022-06-01) to 3.1") && r.has("tiny 1.1"), "a fork's one file among the original's: " + r.out);
    check(r.has("Known: 2 libraries and the edited copies in 1 project, data from"), "forks are not counted as libraries: " + r.out);
    replace(spun, "value * 344", "value * 345");
    write(project("overlay") / "core.c", spun);
    r = scan(project("overlay"));
    check(r.code == 1 && r.has("1 changed file"), "an edit in the fork's file: " + r.out);

    std::string back = core11;
    replace(back, "    int total_5 = value * 196;\n", "    if (value < 0) return core_refuse(value);\n    int total_5 = value * 196;\n");
    replace(back, "value * 48;", "value * 49;");
    write(project("backport") / "core.c", back);
    write(project("backport") / "tiny.h", h11);
    r = scan(project("backport"));
    check(r.code == 1 && r.has("added (upstream has this later)  if (value < 0)"), "a backport is still a change: " + r.out);

    // The added line exists in another file of the library. It is still local.
    std::string inc = core11;
    replace(inc, "#include <stdlib.h>\n", "#include <stdlib.h>\n#include <unistd.h>\n");
    write(project("include") / "core.c", inc);
    r = scan(project("include"));
    check(r.code == 1 && r.has("3: added  #include <unistd.h>"), "a line known from another file: " + r.out);

    std::string cut = core11;
    replace(cut, "        core_report(\"step 9\", total_9);\n", "");
    write(project("cut") / "core.c", cut);
    r = scan(project("cut"));
    check(r.code == 1 && r.has("1 upstream statement missing before this line"), "a removed line: " + r.out);

    write(project("mixed") / "tiny.h", h11);
    write(project("mixed") / "extra.c", extra11);
    write(project("mixed") / "core.c", core);
    r = scan(project("mixed"));
    check(r.code == 0 && r.has("core.c: from 1.2"), "a file of another release: " + r.out);

    std::string other = "#include <stdlib.h>\n#include \"tiny.h\"\n";
    for (int i = 0; i < 30; ++i)
        other += "double area_" + std::to_string(i) + "(double side) {\n    side += margin[" + std::to_string(i) +
                 "];\n    return side * side;\n}\n";
    write(project("other") / "core.c", other);
    write(project("other") / "tiny.h", "#ifndef TINY_H\n#define TINY_H\nint nothing_in_common(void);\n#endif\n");
    r = scan(project("other"));
    check(r.code == 0 && r.has("no library copy found"), "same names, other code: " + r.out);

    std::string big = code("own", 60) + core11;
    write(project("inside") / "all.c", big);
    r = scan(project("inside"), "--all");
    check(r.code == 0 && r.has("all.c: holds tiny code"), "library code inside a bigger file: " + r.out);

    r = scan(project("edit"), "--json");
    check(r.code == 1 && r.has("\"state\":\"changed\"") && r.has("\"line\":" + std::to_string(line)), "json: " + r.out);

    // Accepting an edit covers this edit only.
    fs::path list = project("edit") / "rscopied.accept";
    r = scan(project("edit"), "--accept");
    check(r.code == 0 && r.has("1 changed file accepted"), "accept: " + r.out);
    write(list, "# keeps the old limit\n" + read(list));
    r = scan(project("edit"));
    check(r.code == 0 && r.has("core.c: changed, accepted") && r.has("0 changed files, 1 more accepted"), "accepted edit: " + r.out);
    std::string twice = edit;
    replace(twice, "value * 381", "value * 382");
    write(project("edit") / "core.c", twice);
    r = scan(project("edit"));
    check(r.code == 1 && r.has("rscopied.accept no longer covers core.c"), "a second edit is reported: " + r.out);
    r = scan(project("edit"), "--accept");
    std::string text = read(list);
    check(r.code == 0 && text.find("# keeps the old limit\n") == 0 &&
              text.find(" core.c") == text.rfind(" core.c") && scan(project("edit")).code == 0,
          "accept updates the line and keeps notes: " + text);
    write(project("edit") / "core.c", core11);
    r = scan(project("edit"));
    check(r.code == 0 && r.has("no longer covers core.c"), "an entry without an edit: " + r.out);
    write(list, "core.c is fine\n");
    r = scan(project("edit"));
    check(r.code == 2 && r.has("rscopied.accept:1: expected a hash and a path"), "a broken accept file: " + r.out);
    fs::remove(list);
    write(project("edit") / "core.c", edit);

    // File names and code from the project must not turn into commands.
    std::string trap = core11;
    replace(trap, "value * 344", "value * 345); \n::error::made up\n (value");
    write(project("trap") / "a, b%/core.c", trap);
    r = scan(project("trap"), "--github");
    std::size_t stop = r.out.find("::stop-commands::"), mark = r.out.find("::error file=a%2C b%25/core.c,line=");
    std::string token = stop == 0 ? r.out.substr(17, r.out.find('\n') - 17) : "?";
    token.erase(token.find_last_not_of("\r") + 1);
    std::size_t resume = r.out.find("::" + token + "::");
    check(r.code == 1 && stop == 0 && mark != std::string::npos && resume != std::string::npos && resume < mark,
          "output for GitHub Actions: " + r.out);

    r = run(q(program) + " --data " + q(work / "tiny.dat") + " --list");
    check(r.code == 0 && r.has("tiny, up to 1.2"), "list of libraries: " + r.out);
    check(scan(project("edit"), "--json --github").code == 2, "two kinds of output at once");

    check(scan(project("missing")).code == 2, "a missing folder is an error");
    std::string bytes = read(work / "tiny.dat");
    for (std::size_t at : {std::size_t(0), bytes.size() / 3, bytes.size() - 1}) {
        std::string bad = bytes;
        bad[at] = static_cast<char>(bad[at] ^ 0x20);
        bool caught = false;
        try {
            read_data(bad);
        } catch (const std::runtime_error&) {
            caught = true;
        }
        check(caught, "a damaged data file is refused");
    }
    write(work / "bad.dat", bytes.substr(0, bytes.size() / 2));
    r = run(q(program) + " --data " + q(work / "bad.dat") + " " + q(project("plain")));
    check(r.code == 2 && r.has("damaged"), "damaged data ends with 2: " + r.out);
}

// What the real recipe says about the files of a library. Its history is replaced by dir.
std::string recipe(const std::string& name, const fs::path& dir) {
    std::string all = "\n" + read(recipes), head = "\nlibrary " + name + "\n";
    std::erase(all, '\r');
    std::size_t at = all.find(head);
    if (at == std::string::npos) throw std::runtime_error("no recipe for " + name);
    std::istringstream in(all.substr(at + head.size(), all.find("\nlibrary ", at + 1) - at - head.size()));
    std::string out = "library " + name + "\nhome x\ngit " + url_of(dir) + "\nbrowse x/{path}\n";
    for (std::string line; std::getline(in, line);)
        for (const char* key : {"files ", "built ", "borrowed ", "map ", "configure "})
            if (line.starts_with(key)) out += line + "\n";
    return out + "\n";
}

// Files of other projects that were once called changed copies. The recipes keep that from happening.
// Whatever somebody puts into the folder, only rscopied.accept is written and the
// scan comes to an end. Uses the data of test_copies().
// Everything in a folder: names, contents and times.
std::string state_of(const fs::path& root) {
    std::vector<std::string> all;
    for (const auto& e : fs::recursive_directory_iterator(root)) {
        std::string s = e.path().generic_string();
        const fs::file_status st = e.symlink_status();
        if (fs::is_symlink(st)) s += " -> " + fs::read_symlink(e.path()).generic_string();
        else if (fs::is_regular_file(st)) s += " " + std::to_string(static_cast<long long>(e.last_write_time().time_since_epoch().count())) + " " + read(e.path());
        all.push_back(s + " " + std::to_string(static_cast<int>(st.permissions())));
    }
    std::sort(all.begin(), all.end());
    return joined(all);
}

// Edits are carried over to a later release.
void test_carry() {
    const fs::path at = work / "carry", v10 = at / "tiny-1.0", v11 = at / "tiny-1.1", v12 = at / "tiny-1.2", app = at / "app", lib = app / "lib/tiny", out = at / "out";
    fs::create_directories(at);
    for (const char* v : {"1.0", "1.1", "1.2"}) {
        Result r = run("git -c core.autocrlf=false -c advice.detachedHead=false clone -q -b v" + std::string(v) + " " + q(work / "upstream") + " " + q(at / ("tiny-" + std::string(v))));
        if (r.code != 0) throw std::runtime_error("git clone: " + r.out);
    }
    const std::string guide = "How to build it\n\nRun make.\nThen run make install.\nThat is all there is.\n";
    write(v11 / "guide.txt", guide);
    write(v12 / "guide.txt", "How to build tiny\n\nRun make.\nThen run make install.\nThat is all there is.\n");
    auto carry = [&](const fs::path& from, const fs::path& to, const fs::path& folder, const std::string& more = "") {
        return run(q(program) + " --data " + q(work / "tiny.dat") + " --old " + q(from) + " --new " + q(to) + " --out " + q(out) + " " + more + " " + q(folder));
    };
    auto reset = [&] {
        fs::remove_all(app);
        fs::remove_all(out);
        for (const char* f : {"core.c", "extra.c", "tiny.h", "lock.h", "guide.txt"}) write(lib / f, read(v11 / f));
        write(lib / "ours.txt", "ours\n");
        write(app / "main.c", "int main(void) { return 0; }\n");
    };
    auto edit = [&](const fs::path& f, const std::string& from, const std::string& to) {
        std::string s = read(f);
        replace(s, from, to);
        write(f, s);
    };

    reset();
    edit(lib / "core.c", "value * 344", "value * 345");
    edit(lib / "guide.txt", "Then run", "Never run");
    std::string before = state_of(at);
    Result r = carry(v11, v12, app);
    std::string want = read(v12 / "core.c");
    replace(want, "value * 344", "value * 345");
    check(r.code == 0 && read(out / "lib/tiny/core.c") == want, "an edit in the new release: " + r.out);
    check(read(out / "lib/tiny/tiny.h") == read(v12 / "tiny.h") && read(out / "lib/tiny/extra.c") == read(v12 / "extra.c"), "files without edits are those of the new release");
    check(read(out / "lib/tiny/guide.txt") == "How to build tiny\n\nRun make.\nNever run make install.\nThat is all there is.\n", "a file that is no C is merged too: " + r.out);
    check(!fs::exists(out / "lib/tiny/ours.txt") && !fs::exists(out / "main.c") && r.has("ours.txt"), "files of the project are named and not written: " + r.out);
    check(r.has("lib/tiny: tiny 1.1") && r.has("1.2") && r.has("345") && r.has("no conflict"), "the report: " + r.out);
    check(!fs::exists(at / "out.part"), "nothing else is left");
    // The edit is all that is left to see afterwards.
    Result again = scan(out);
    check(again.code == 1 && again.has("tiny 1.2") && again.has("1 changed file"), "the result is 1.2 with one edit: " + again.out);
    fs::remove_all(out);
    check(state_of(at) == before, "the three folders are left alone");

    // Both sides changed the same line, or made the same change.
    reset();
    edit(lib / "core.c", "return total_10 + 10;", "return total_10 + 11;");
    edit(lib / "core.c", "return total_11 + 11;", "return total_11 + 21;");
    r = carry(v11, v12, app);
    std::string got = read(out / "lib/tiny/core.c");
    check(r.code == 1 && got.find("<<<<<<< yours\n    return total_10 + 11;\n=======\n    return total_10 + 20;\n>>>>>>> 1.2\n") != std::string::npos, "conflict marks: " + r.out);
    check(r.has("1 conflict") && r.has("1.2 has it too"), "both are named: " + r.out);

    // The folder may be the library's own.
    reset();
    edit(lib / "core.c", "value * 344", "value * 345");
    r = carry(v11, v12, lib);
    check(r.code == 0 && read(out / "core.c") == want, "the library's own folder: " + r.out);

    // Line ends of the project.
    reset();
    auto dos = [](const std::string& s) {
        std::string t;
        for (char c : s) t += c == '\n' ? "\r\n" : std::string(1, c);
        return t;
    };
    edit(lib / "core.c", "value * 344", "value * 345");
    for (const char* f : {"core.c", "extra.c"}) write(lib / f, dos(read(lib / f)));
    r = carry(v11, v12, app);
    check(r.code == 0 && read(out / "lib/tiny/core.c") == dos(want) && read(out / "lib/tiny/extra.c") == dos(read(v12 / "extra.c")), "line ends stay: " + r.out);

    // The wrong old release.
    reset();
    edit(lib / "core.c", "value * 344", "value * 345");
    r = carry(v10, v12, app);
    check(r.code == 2 && r.has("tiny 1.1") && r.has("1.0") && !fs::exists(out) && !fs::exists(at / "out.part"), "the old folder is another release: " + r.out);
    edit(v11 / "extra.c", "value * 48", "value * 49");
    r = carry(v11, v12, app);
    check(r.code == 2 && r.has("extra.c") && !fs::exists(out), "the old folder has edits: " + r.out);
    edit(v11 / "extra.c", "value * 49", "value * 48");
    r = carry(v12, v12, app);
    check(r.code == 2 && !fs::exists(out), "nothing to do: " + r.out);
    r = carry(lib, v12, app);
    check(r.code == 2, "a changed copy is no release: " + r.out);
    r = carry(v11, app / "nowhere", app);
    check(r.code == 2, "no new release: " + r.out);

    // An edited file that comes from another release than the rest: what upstream fixed
    // in between must not look like an edit.
    reset();
    write(lib / "core.c", read(v10 / "old/core.c"));
    edit(lib / "core.c", "value * 344", "value * 345");
    r = carry(v11, v12, app);
    check(r.code == 1 && r.has("core.c") && r.has("1.0") && !fs::exists(out / "lib/tiny/core.c"), "a file from another release is not merged: " + r.out);
    reset();
    write(lib / "core.c", read(v10 / "old/core.c"));
    r = carry(v11, v12, app);
    check(r.code == 0 && read(out / "lib/tiny/core.c") == read(v12 / "core.c"), "without edits it is taken from the new one: " + r.out);
    // The same with so much of the project's own code that it only holds the library's.
    reset();
    write(lib / "core.c", read(v10 / "old/core.c") + code("mine", 8));
    r = carry(v11, v12, app);
    check(r.code == 1 && r.has("comes from 1.0") && !fs::exists(out / "lib/tiny/core.c"), "a file with much more in it, from another release: " + r.out);
    reset();
    write(lib / "core.c", read(v11 / "core.c") + code("mine", 8));
    r = carry(v11, v12, app);
    check(r.code == 0 && read(out / "lib/tiny/core.c") == read(v12 / "core.c") + code("mine", 8), "a file with much more in it: " + r.out);

    // Going back is possible, but said.
    reset();
    for (const char* f : {"core.c", "extra.c", "tiny.h"}) write(lib / f, read(v12 / f));
    r = carry(v12, v11, app);
    check(r.code == 0 && r.has("1.1 is older than 1.2"), "to an older release: " + r.out);

    // Nothing left that could be written.
    fs::remove_all(app);
    fs::remove_all(out);
    write(app / "core.c", read(v11 / "core.c"));
    edit(app / "core.c", "value * 344", "value * 345");
    const std::string kept = read(v12 / "core.c");
    write(v12 / "core.c", kept + std::string(1, '\0'));
    r = carry(v11, v12, app);
    check(r.code == 2 && r.has("nothing was written") && !fs::exists(out), "nothing to write: " + r.out);
    write(app / "extra.c", read(v11 / "extra.c"));
    r = carry(v11, v12, app);
    check(r.code == 1 && r.has("1 file written") && r.has("1 file left to you"), "files that are not written do not count: " + r.out);
    write(v12 / "core.c", kept);

    // Files that upstream took out, moved or added.
    const fs::path later = at / "tiny-later";
    fs::copy(v12, later, fs::copy_options::recursive);
    fs::remove(later / "lock.h");
    fs::create_directories(later / "src");
    fs::rename(later / "extra.c", later / "src/extra.c");
    fs::rename(later / "guide.txt", later / "src/unrelated.txt");
    write(later / "brand_new.c", code("brand", 9));
    reset();
    edit(lib / "extra.c", "value * 48", "value * 49");
    r = carry(v11, later, app);
    std::string moved = read(v12 / "extra.c");
    replace(moved, "value * 48", "value * 49");
    check(r.code == 0 && r.has("lock.h") && !fs::exists(out / "lib/tiny/lock.h"), "a file that is gone: " + r.out);
    check(read(out / "lib/tiny/extra.c") == moved && r.has("src/extra.c"), "a file that upstream has moved: " + r.out);
    check(r.has("brand_new.c") && !fs::exists(out / "lib/tiny/brand_new.c"), "a file that is new: " + r.out);
    fs::remove_all(out);
    edit(lib / "lock.h", "held_.unlock();", "held_.unlock_now();");
    r = carry(v11, later, app);
    check(r.code == 1 && r.has("lock.h"), "a file that is gone and had an edit: " + r.out);

    // Where the result may go.
    reset();
    write(out / "mine", "mine\n");
    before = state_of(at);
    check(carry(v11, v12, app).code == 2 && state_of(at) == before, "a folder that is there already");
    fs::remove_all(out);
    write(out, "mine\n");
    check(carry(v11, v12, app).code == 2 && read(out) == "mine\n", "a file in its place");
    fs::remove(out);
    write(at / "out.part/mine", "mine\n");
    check(carry(v11, v12, app).code == 2 && read(at / "out.part/mine") == "mine\n" && !fs::exists(out), "something in the way");
    fs::remove_all(at / "out.part");
    before = state_of(at);
    for (const fs::path& to : {app / "out", lib / "out", v11 / "out", v12 / "out", app / "lib/../out", at / "missing/out"}) {
        r = run(q(program) + " --data " + q(work / "tiny.dat") + " --old " + q(v11) + " --new " + q(v12) + " --out " + q(to) + " " + q(app));
        check(r.code == 2 && state_of(at) == before, "not into " + to.string() + ": " + r.out);
    }
    for (const char* some : {"--old", "--new", "--out", "--also", "--learn", "--data"}) {
        r = run(q(program) + " " + q(app) + " " + some);
        check(r.code == 2 && r.has(std::string(some) + " needs"), "an option without its value: " + r.out);
    }
    for (const char* some : {"--old x", "--new x", "--out x", "--old x --new y", "--old x --new y --out z --json", "--old x --new y --out z --accept"})
        check(scan(app, some).code == 2, some);
    check(state_of(at) == before, "options that do not fit write nothing");

    // Two copies, or none.
    write(app / "second/core.c", read(v11 / "core.c"));
    r = carry(v11, v12, app);
    check(r.code == 2 && r.has("lib/tiny") && r.has("second") && !fs::exists(out), "two copies: " + r.out);
    // The one in the given folder is meant if there is one, even with another inside.
    write(lib / "more/core.c", read(v11 / "core.c"));
    r = carry(v11, v12, lib);
    check(r.code == 0 && r.has("more: another copy") && fs::exists(out / "core.c") && !fs::exists(out / "more"), "a copy inside another: " + r.out);
    // Headers in one folder and code in another are one copy.
    reset();
    fs::create_directories(app / "include/deep");
    fs::rename(lib / "extra.c", app / "include/deep/extra.c");
    edit(app / "include/deep/extra.c", "value * 48", "value * 49");
    r = carry(v11, v12, app);
    check(r.code == 0 && fs::exists(out / "lib/tiny/core.c") && read(out / "include/deep/extra.c").find("value * 49") != std::string::npos, "one copy in two folders: " + r.out);
    fs::remove_all(out);
    fs::remove_all(app);
    write(app / "main.c", "int main(void) { return 0; }\n");
    r = carry(v11, v12, app);
    check(r.code == 2 && !fs::exists(out), "no copy: " + r.out);

    // Links lead out of the folders, for reading and for writing.
    reset();
    edit(lib / "core.c", "value * 344", "value * 345");
    const fs::path secret = work / "secret";
    write(secret / "guide.txt", guide);
    write(secret / "deep/guide.txt", guide);
    std::error_code ec;
    fs::remove(lib / "guide.txt");
    fs::create_symlink(secret / "guide.txt", lib / "guide.txt", ec);
    if (!ec) {
        fs::create_directory_symlink(secret, lib / "deep", ec);
        before = state_of(at) + state_of(secret);
        r = carry(v11, v12, app);
        check(r.code == 0 && !fs::exists(out / "lib/tiny/guide.txt") && !fs::exists(out / "lib/tiny/deep"), "links in the project are not followed: " + r.out);
        fs::remove_all(out);
        reset();
        fs::rename(v12 / "guide.txt", at / "guide.kept");
        fs::create_symlink(secret / "guide.txt", v12 / "guide.txt");
        r = carry(v11, v12, app);
        check(!fs::exists(out / "lib/tiny/guide.txt"), "links in the new release are not followed: " + r.out);
        fs::remove(v12 / "guide.txt");
        fs::rename(at / "guide.kept", v12 / "guide.txt");
        fs::remove_all(out);
        // Not into the project through a link either.
        fs::create_directory_symlink(app, at / "side");
        before = state_of(app);
        r = run(q(program) + " --data " + q(work / "tiny.dat") + " --old " + q(v11) + " --new " + q(v12) + " --out " + q(at / "side/out") + " " + q(app));
        check(r.code == 2 && state_of(app) == before, "a link into the project: " + r.out);
        fs::remove(at / "side");
        fs::create_symlink(secret / "nothing", out);
        r = carry(v11, v12, app);
        check(r.code == 2 && !fs::exists(secret / "nothing"), "a link in place of the result: " + r.out);
        fs::remove(out);
    }

    // A file that is no text cannot be merged. One without edits is taken over.
    reset();
    const std::string zero(1, '\0');
    for (const fs::path& d : {v11, v12, lib}) write(d / "logo.bin", "logo" + zero + (d == v12 ? "2" : "1"));
    r = carry(v11, v12, app);
    check(r.code == 0 && read(out / "lib/tiny/logo.bin") == "logo" + zero + "2", "a file that is no text: " + r.out);
    fs::remove_all(out);
    write(lib / "logo.bin", "logo" + zero + "1!");
    r = carry(v11, v12, app);
    check(r.code == 1 && r.has("logo.bin") && !fs::exists(out / "lib/tiny/logo.bin"), "an edited file that is no text: " + r.out);

    // In a Makefile a tab and eight blanks are two things, whatever its name ends in.
    for (const char* name : {"Makefile.in", "makefile.inc"}) {
        reset();
        const std::string make = "all:\n\tcc core.c\n\nclean:\n\trm core.o\n\n# the end\n", mine = "all:\n\tcc core.c\n\nclean:\n        rm core.o\n\n# the end\n";
        write(v11 / name, make);
        write(v12 / name, "# tiny\n" + make);
        write(lib / name, mine);
        r = carry(v11, v12, app);
        check(r.code == 0 && read(out / "lib/tiny" / name) == "# tiny\n" + mine && r.has("1 edit carried over"), "blanks in a Makefile: " + r.out);
        fs::remove(v11 / name);
        fs::remove(v12 / name);
    }

    // Line ends of old Macs: untouched files are fine, edited ones cannot be merged by lines.
    reset();
    for (const char* f : {"core.c", "extra.c"}) {
        std::string s = read(lib / f);
        std::replace(s.begin(), s.end(), '\n', '\r');
        write(lib / f, s);
    }
    edit(lib / "core.c", "value * 344", "value * 345");
    r = carry(v11, v12, app);
    check(r.code == 1 && r.has("core.c: not written") && !fs::exists(out / "lib/tiny/core.c") && read(out / "lib/tiny/extra.c") == read(v12 / "extra.c"),
          "line ends of old Macs: " + r.out);
    fs::remove(v11 / "logo.bin");
    fs::remove(v12 / "logo.bin");
}

// Data made from the releases of a library that is not in the data.
void test_learn() {
    const fs::path at = work / "learn", app = at / "app", out = at / "kit.dat";
    // Nothing in it is like the other test files.
    auto other = [](std::string c) {
        for (auto [from, to] : {std::pair<std::string, std::string>{"total_", "teeth_"}, {"value", "size"}, {"limit", "most"}})
            for (std::size_t p = 0; (p = c.find(from, p)) != std::string::npos; p += to.size()) c.replace(p, from.size(), to);
        return c;
    };
    const std::string gear = other(code("gear", 10)), cog = other(code("cog", 9)), wheel = other(code("wheel", 9));
    auto header = [](const std::string& v) { return "#ifndef KIT_H\n#define KIT_H\n#define KIT_LIMIT 3\n#define KIT_VERSION \"" + v + "\"\nint gear_step_1(int value, int limit);\nint gear_step_2(int value, int limit);\n#endif\n"; };
    // 1.9 comes before 1.10. The second one was unpacked with a folder of its own in it.
    std::string g19 = gear, g110 = gear;
    replace(g19, "size * 344", "size * 440");
    replace(g110, "size * 344", "size * 441");
    write(at / "kit-1.2/kit.h", header("1.2"));
    write(at / "kit-1.2/gear.c", gear);
    write(at / "kit-1.2/cog.c", cog);
    write(at / "kit-1.10/kit-1.10/kit.h", header("1.10"));
    write(at / "kit-1.10/kit-1.10/src/gear.c", g110);
    write(at / "kit-1.10/kit-1.10/src/wheel.c", wheel);
    write(at / "kit-1.9/kit.h", header("1.9"));
    write(at / "kit-1.9/gear.c", g19);
    write(at / "kit-1.9/cog.c", cog);
    // It ships a library that is known.
    const std::string core11 = read(work / "carry/tiny-1.1/core.c");
    write(at / "kit-1.9/deps/core.c", core11);
    write(at / "kit-1.9/deps/core_notes.txt", "no code\n");
    const std::string all = q(at / "kit-1.10") + " " + q(at / "kit-1.2") + " " + q(at / "kit-1.9");
    auto learn = [&](const std::string& name, const fs::path& to, const std::string& folders) {
        return run(q(program) + " --data " + q(work / "tiny.dat") + " --learn " + name + " --out " + q(to) + " " + folders);
    };
    auto look = [&](const fs::path& folder, const std::string& more = "") { return scan(folder, "--also " + q(out) + " " + more); };

    std::string before = state_of(at);
    Result r = learn("kit", out, all);
    check(r.code == 0 && r.has("kit: 3 releases, 1.2 to 1.10") && r.has("KIT_VERSION") && r.has("1 file of tiny"), "learning a library: " + r.out);
    check(!fs::exists(at / "kit.dat.part") && read(out).find("gear_step") == std::string::npos, "the data has no source text");
    const std::string data = read(out);
    fs::remove(out);
    check(state_of(at) == before, "the releases are left alone");
    write(out, data);
    before = state_of(at);
    r = learn("kit", out, all);
    check(r.code == 2 && r.has("already") && state_of(at) == before, "a data file is not replaced: " + r.out);

    write(app / "third/kit.h", header("1.9"));
    write(app / "third/gear.c", g19);
    write(app / "third/cog.c", cog);
    r = scan(app);
    check(r.code == 0 && r.has("no library copy"), "without its data the library is not known: " + r.out);
    r = look(app);
    check(r.code == 0 && r.has("third: kit 1.9\n") && r.has("3 files: 3 as upstream") && r.has("latest 1.10") && r.has("1 library of your own"), "a copy of an own library: " + r.out);
    std::string mine = g19;
    replace(mine, "teeth_5 + 5;", "teeth_5 + 6;");
    write(app / "third/gear.c", mine);
    r = look(app);
    check(r.code == 1 && r.has("changed, compared with 1.9") && r.has("teeth_5 + 6;") && r.has("upstream: kit-1.9/gear.c"), "an edit in it: " + r.out);
    r = look(app, "--json");
    check(r.has("\"library\":\"kit\"") && r.has("\"upstream_link\":\"kit-1.9/gear.c\""), "the same as JSON: " + r.out);
    check(look(app, "--list").has("kit, up to 1.10"), "the list has it");
    // The known library is still that, and not the one that ships it.
    write(app / "core.c", core11);
    check(look(app).has(".: tiny 1.1"), "a library that is known stays what it is");
    fs::remove(app / "core.c");
    // Both versions of this file say so.
    write(app / "third/kit.h", header("1.1"));
    r = look(app);
    check(r.has("states version 1.1, older than any known (1.2)"), "a version from before: " + r.out);
    write(app / "third/kit.h", header("1.9"));

    // Its edits can be taken along as well, and the file has moved.
    r = run(q(program) + " --data " + q(work / "tiny.dat") + " --also " + q(out) + " --old " + q(at / "kit-1.9") + " --new " + q(at / "kit-1.10") + " --out " + q(at / "merged") + " " + q(app));
    std::string want = g110;
    replace(want, "teeth_5 + 5;", "teeth_5 + 6;");
    check(r.code == 0 && read(at / "merged/third/gear.c") == want && r.has("src/gear.c") && r.has("cog.c: not in 1.10"), "an edit in it taken along: " + r.out);

    // What does not work.
    auto refused = [&](const Result& x, const std::string& what) { check(x.code == 2 && !fs::exists(at / "no.dat") && !fs::exists(at / "no.dat.part"), what + ": " + x.out); };
    refused(learn("tiny", at / "no.dat", all), "the name of a known library");
    refused(learn("\"\"", at / "no.dat", all), "no name");
    refused(learn("kit", at / "no.dat", q(at / "kit-1.2") + " " + q(at / "nowhere")), "a folder that is not there");
    refused(learn("kit", at / "no.dat", q(at / "kit-1.2") + " " + q(at / "kit-1.2")), "the same release twice");
    refused(learn("kit", at / "missing/no.dat", all), "no folder for the file");
    r = learn("kit", at / "kit-1.2/no.dat", all);
    check(r.code == 2 && !fs::exists(at / "kit-1.2/no.dat"), "not into a release: " + r.out);
    refused(run(q(program) + " --data " + q(work / "tiny.dat") + " --learn kit " + all), "no --out");
    refused(run(q(program) + " --data " + q(work / "tiny.dat") + " --learn kit --out " + q(at / "no.dat")), "no releases");
    write(at / "empty-1/readme.txt", "x\n");
    refused(learn("kit", at / "no.dat", q(at / "empty-1")), "a release without code");
    r = scan(app, "--also " + q(out) + " --also " + q(out));
    check(r.code == 2 && r.has("already"), "the same data twice: " + r.out);
    write(at / "bad.dat", data.substr(0, data.size() / 2));
    check(scan(app, "--also " + q(at / "bad.dat")).code == 2, "half a data file");
    // A data file may come with somebody's project.
    Data odd;
    odd.libraries.emplace_back().name = "kit\n::error::x";
    write(at / "odd.dat", write_data(odd));
    r = scan(app, "--also " + q(at / "odd.dat"));
    check(r.code == 2 && !r.has("\n::error::"), "names in a data file: " + r.out);
    std::error_code ec;
    fs::create_symlink(at / "victim.dat", at / "no.dat", ec);
    if (!ec) {
        r = learn("kit", at / "no.dat", all);
        check(r.code == 2 && !fs::exists(at / "victim.dat"), "a link in place of the data file: " + r.out);
        fs::remove(at / "no.dat");
        // A link in a release is not read.
        write(work / "secret/leak.c", code("leak", 9));
        fs::create_symlink(work / "secret/leak.c", at / "kit-1.2/leak.c");
        check(learn("kit", at / "linked.dat", all).has("4 files in"), "links in a release");
        fs::remove(at / "kit-1.2/leak.c");
    }

    // A release candidate comes before its release.
    auto stamp = [&](const std::string& folder, const std::string& v, const std::string& n) {
        std::string g = gear;
        replace(g, "size * 344", "size * " + n);
        write(at / folder / "kit.h", header(v));
        write(at / folder / "gear.c", g);
        return q(at / folder) + " ";
    };
    r = learn("kit", at / "rc.dat", stamp("rc/kit-2.0", "2.0", "500") + stamp("rc/kit-2.0-rc1", "2.0-rc1", "501") + stamp("rc/kit-2.0-beta2", "2.0-beta2", "502") + stamp("rc/kit-1.9", "1.9", "503"));
    check(r.code == 0 && r.has("4 releases, 1.9 to 2.0\n"), "release candidates: " + r.out);
    r = scan(at / "rc/kit-2.0-rc1", "--also " + q(at / "rc.dat"));
    check(r.has("1 later release, latest 2.0\n"), "a release after its candidate: " + r.out);
    fs::remove(at / "rc.dat");
    learn("kit", at / "rc.dat", q(at / "rc/kit-2.0-rc1"));
    r = scan(app, "--list --also " + q(at / "rc.dat"));
    check(r.has("kit, up to 2.0-rc1\n"), "a library with nothing but a candidate: " + r.out);

    // Dates as versions.
    r = learn("kit", at / "day.dat", stamp("day/kit-2024-06-01", "2024-06-01", "500") + stamp("day/kit-2024-01-05", "2024-01-05", "501"));
    r = scan(at / "day/kit-2024-01-05", "--also " + q(at / "day.dat"));
    check(r.has("1 later release, latest 2024-06-01\n"), "releases called by their day: " + r.out);
    r = scan(app, "--list --also " + q(at / "day.dat"));
    check(r.has("kit, up to 2024-06-01\n"), "the last of them: " + r.out);

    // kit_1_83_0 states 1.83.0.
    r = learn("kit", at / "under.dat", stamp("under/kit_1_83_0", "1.83.0", "500"));
    check(r.code == 0 && r.has("states its version in kit.h: KIT_VERSION"), "underscores in the name of a folder: " + r.out);

    // A link has no blanks in it.
    learn("kit", at / "blank.dat", stamp("kit 3.1", "3.1", "500"));
    Data web = read_data(read(at / "blank.dat"));
    web.libraries.at(0).browse = "https://example.com/{tag}/{path}";
    write(at / "web.dat", write_data(web));
    stamp("web", "3.1", "555");
    r = scan(at / "web", "--also " + q(at / "web.dat"));
    check(r.code == 1 && r.has("upstream: https://example.com/kit%203.1/gear.c\n"), "a link with blanks: " + r.out);
    web.libraries.at(0).files.at(0).versions.clear();
    web.libraries.at(0).files.at(0).runs.clear();
    write(at / "web.dat", write_data(web));
    r = scan(at / "web", "--also " + q(at / "web.dat"));
    check(r.code == 2 && r.has("damaged"), "a file without versions in the data: " + r.out);

    // The version in the name of a folder, and in three macros.
    write(at / "v2/lib3d2-4.5.6-src/three.h", "#define THREE_VERSION_MAJOR 4\n#define THREE_VERSION_MINOR 5\n#define THREE_VERSION_PATCH 6\n" + code("three", 6));
    r = learn("three", at / "three.dat", q(at / "v2/lib3d2-4.5.6-src"));
    check(r.code == 0 && r.has("1 release, 4.5.6-src"), "a name with other numbers in it: " + r.out);
    fs::rename(at / "v2/lib3d2-4.5.6-src", at / "v2/lib3d2-4.5.6");
    fs::remove(at / "three.dat");
    r = learn("three", at / "three.dat", q(at / "v2/lib3d2-4.5.6"));
    check(r.code == 0 && r.has("THREE_VERSION_MAJOR THREE_VERSION_MINOR THREE_VERSION_PATCH"), "a version in three macros: " + r.out);
}

void test_hostile() {
    const std::string edited = read(project("edit") / "core.c");
    std::error_code ec;
    Result r;

    // The accept file leads out of the folder.
    const fs::path victim = work / "victim.txt", link = project("link") / "rscopied.accept";
    write(project("link") / "core.c", edited);
    write(victim, "# mine\n");
    fs::create_symlink(victim, link, ec);
    if (!ec) {
        r = scan(project("link"), "--accept");
        check(r.code == 2 && read(victim) == "# mine\n", "accept does not write through a link: " + r.out);
        fs::remove(victim);
        r = scan(project("link"), "--accept");
        check(r.code == 2 && !fs::exists(victim), "accept does not make the file a link points to: " + r.out);
        fs::remove(link);
#ifndef _WIN32
        fs::create_symlink("/dev/null", link);
        check(scan(project("link")).code == 2, "a device as accept file");
        fs::remove(link);
#endif
    }
    fs::create_directories(link);
    check(scan(project("link")).code == 2, "a folder as accept file");
    fs::remove_all(link);

    // Something of the user's has the name that the new list gets for a moment.
    write(project("link") / "rscopied.accept.new", "mine\n");
    r = scan(project("link"), "--accept");
    check(r.code == 2 && read(project("link") / "rscopied.accept.new") == "mine\n" && !fs::exists(link),
          "a file in the way is left alone: " + r.out);
    fs::remove(project("link") / "rscopied.accept.new");
    r = scan(project("link"), "--accept");
    check(r.code == 0 && fs::exists(link) && !fs::exists(project("link") / "rscopied.accept.new"), "accept cleans up: " + r.out);

    // An accept file with a carriage return in a name must not start a line of its own.
    write(link, "0123456789abcdef a.c\r::error::b\n");
    r = scan(project("link"), "--github");
    check(r.has("no longer covers a.c?::error::b"), "names from the accept file are cleaned: " + r.out);

#ifndef _WIN32
    // Nor may the name of a folder.
    write(project("command") / "::error::x/core.c", edited);
    r = scan(project("command"));
    check(r.code == 1 && r.out.compare(0, 2, "::") != 0 && r.has("./::error::x: tiny") && !r.has("\n  ::"), "a folder that looks like a command: " + r.out);
#endif

    // The list would not find this name again.
    write(project("blank") / " core.c", edited);
    r = scan(project("blank"), "--accept");
    check(r.code == 2 && !fs::exists(project("blank") / "rscopied.accept"), "a name that starts with a blank: " + r.out);

    // Names that are no text in the system's own encoding, or none at all.
    const std::u8string far = u8"\u6587\u4ef6 \u011f\u0131\u015f";
    write(project("names") / far / "core.c", edited);
    r = scan(project("names"));
    check(r.code == 1 && r.has("\xe6\x96\x87\xe4\xbb\xb6 \xc4\x9f\xc4\xb1\xc5\x9f: tiny") && r.has("345"), "a folder with letters from everywhere: " + r.out);
    r = run(q(program) + " --data " + q(work / "tiny.dat") + " \"" + project("names").string() + "/\xe6\x96\x87\xe4\xbb\xb6 \xc4\x9f\xc4\xb1\xc5\x9f\"");
    check(r.code == 1 && r.has("core.c: changed"), "the same folder as argument: " + r.out);
#ifdef _WIN32
    write(project("odd") / fs::path(L"\xd800.d") / "core.c", edited);
    r = scan(project("odd"));
    check(r.code == 1 && r.has("core.c: changed"), "a name that is no text: " + r.out);
#else
    fs::create_directories(project("odd") / "\xff\x9b", ec);
    if (!ec) {
        write(project("odd") / "\xff\x9b" / "core.c", edited);
        r = scan(project("odd"), "--json");
        check(r.code == 1 && !r.has("\xff") && r.has("\\ufffd\\ufffd/core.c"), "json stays UTF-8: " + r.out);
        r = scan(project("odd"));
        check(r.code == 1 && !r.has("\xff") && !r.has("\x9b") && r.has("??: tiny"), "no terminal codes: " + r.out);
    }
#endif

    // The program is found through PATH, and the data is still the one next to it.
    const fs::path bin = work / "bin", away = work / "away";
    fs::create_directories(bin);
    fs::copy_file(program, bin / fs::path(program).filename());
    fs::copy_file(work / "tiny.dat", bin / "rscopied.dat");
    write(away / "rscopied.dat", "not the data");
#ifdef _WIN32
    r = run("cd /d " + q(away) + " && set \"PATH=" + bin.string() + ";%PATH%\" && rscopied " + q(project("edit")));
    // cmd.exe looks into the current folder first.
    write(away / "git.bat", "@echo planted> planted.txt\r\n@exit /b 1\r\n");
    run("cd /d " + q(away) + " && " + q(builder) + " --recipes " + q(work / "recipes/libraries.txt") + " --cache " + q(work / "cache2") +
        " --out " + q(work / "again.dat"));
    check(!fs::exists(away / "planted.txt"), "the build runs the git from PATH");
#else
    r = run("cd " + q(away) + " && PATH=" + q(bin) + ":\"$PATH\" rscopied " + q(project("edit")));
#endif
    check(r.code != 2 && r.has("tiny"), "data next to a program found through PATH: " + r.out);

    // The end of an edited line, letters that take two bytes included.
    std::string line = edited;
    line.insert(line.find('\n', line.find("345")), " // a\xc3\xa7");
    write(project("letters") / "core.c", line);
    r = scan(project("letters"));
    check(r.code == 1 && r.has("// a\xc3\xa7\n"), "the last letter of an edited line: " + r.out);

#ifdef __linux__
    // Folders in folders, until the path is too long to open. Once is enough to say so.
    const fs::path here = fs::current_path();
    fs::create_directories(project("deep"));
    fs::current_path(project("deep"));
    for (int i = 0; i < 600; ++i) {
        fs::create_directory("0123456789");
        fs::current_path("0123456789");
    }
    fs::current_path(here);
    r = scan(project("deep"));
    check(r.code == 2 && r.has(", 1 not checked"), "a folder that is too deep: " + r.out.substr(r.out.size() > 300 ? r.out.size() - 300 : 0));
#endif

#if defined(__linux__) && !defined(__SANITIZE_ADDRESS__)
    // Big files that hold next to nothing.
    for (int i = 0; i < 12; ++i)
        write(project("big") / std::to_string(i) / "core.c", edited + std::string(i ? 50u << 20 : 40u << 20, i ? ' ' : '\n'));
    r = run("ulimit -v 1000000 && " + q(program) + " --data " + q(work / "tiny.dat") + " " + q(project("big")));
    check(r.code == 1 && r.has("12 changed files"), "big files do not fill the memory: " + r.out);
    fs::remove_all(project("big"));
#endif

    // The same file with the line ends of old Macs, and a list that Notepad has saved.
    write(project("unix") / "core.c", edited);
    std::string mac = edited;
    std::replace(mac.begin(), mac.end(), '\n', '\r');
    write(project("mac") / "core.c", mac);
    r = scan(project("unix"));
    check(r.code == 1 && scan(project("mac")).out == r.out, "line ends of old Macs: " + scan(project("mac")).out);
    scan(project("unix"), "--accept");
    const fs::path saved = project("unix") / "rscopied.accept";
    write(saved, "\xef\xbb\xbf" + read(saved).substr(read(saved).rfind('\n', read(saved).size() - 2) + 1));
    r = scan(project("unix"));
    check(r.code == 0 && r.has("1 more accepted"), "a list with a byte order mark: " + r.out);

    r = run(q(builder) + " --recipes " + q(work / "recipes/libraries.txt") + " --cache " + q(work / "cache") + " --out " + q(work / "none.dat") + " --only tinny");
    check(r.code == 2 && r.has("tinny") && !fs::exists(work / "none.dat"), "building a library that is not there: " + r.out);

    r = run(q(program) + " --data " + q(work) + " " + q(project("edit")));
    check(r.code == 2 && (r.has("cannot read") || r.has("no library data")), "a folder as data: " + r.out);
}

void test_recipes() {
    std::string settings, jpeg_code, ng_code, lzma_code, retro_code, mbed_code, esp_code, vpn_code;
    for (int i = 0; i < 40; ++i) {
        std::string n = std::to_string(i);
        settings += "; --\n%define SETTING_" + n + " " + std::to_string(i * 7) + "\n";
        jpeg_code += "void jpeg_part_" + n + "(j_compress_ptr cinfo);\n";
        ng_code += "int ng_deflate_" + n + "(deflate_state *s);\n";
        lzma_code += "SRes LzmaDec_Part" + n + "(CLzmaDec *p);\n";
        retro_code += "int retro_inflate_" + n + "(z_streamp strm);\n";
        mbed_code += "err_t mbed_tcp_" + n + "(struct tcp_pcb *pcb);\n";
        esp_code += "err_t esp_udp_" + n + "(struct udp_pcb *pcb);\n";
        vpn_code += "err_t vpn_ip_" + n + "(struct pbuf *p);\n";
    }
    Upstream redis{work / "hiredis"}, jpeg{work / "jpeg"}, font{work / "font"}, ng{work / "ng"}, p7zip{work / "p7zip"},
        zip{work / "zip"}, retro{work / "retro"}, mbed{work / "mbed"}, esp{work / "esp"}, badvpn{work / "badvpn"};
    for (Upstream* up : {&redis, &jpeg, &font, &ng, &p7zip, &zip, &retro, &mbed, &esp, &badvpn}) {
        fs::create_directories(up->dir);
        up->git("init -q -b main");
    }
    write(redis.dir / "hiredis.c", code("redis", 14));
    write(redis.dir / "ngx-queue.h", code("queue", 14));
    redis.commit("2020-01-01");
    write(ng.dir / "deflate.c", ng_code);
    write(ng.dir / "test/fuzz/compress_fuzzer.c", code("fuzzer", 14));
    ng.commit("2020-01-01");
    write(p7zip.dir / "C/LzmaDec.c", lzma_code);
    write(p7zip.dir / "C/fast-lzma2/platform.h", code("platform", 14));
    p7zip.commit("2020-01-01");
    write(zip.dir / "zip.c", code("zip", 14));
    write(zip.dir / "ioapi_mem.c", code("memory", 14));
    zip.commit("2020-01-01");
    std::string table = "const unsigned long table[] = {\n";
    for (int i = 0; i < 40; ++i) table += "0x" + std::to_string(17000000 + i * 7919) + "L, 0x" + std::to_string(23000000 + i * 104729) + "L, 0x7707309" + std::to_string(i % 10) + "L, 0xee0e612cL, 0x990951baL,\n";
    write(retro.dir / "deps/libz/inflate.c", retro_code);
    write(retro.dir / "deps/libz/crc32.c", table + "0 };\nunsigned long crc32(unsigned long crc, const unsigned char* buf, unsigned len) { return crc ^ table[buf[len]]; }\n");
    write(retro.dir / "deps/mbedtls/mbedtls/threading.h", code("threading", 14));
    retro.commit("2020-01-01");
    write(mbed.dir / "features/lwipstack/lwip/src/include/lwip/lwip_errno.h", code("errno", 14));
    write(mbed.dir / "features/lwipstack/lwip/src/core/tcp.c", mbed_code);
    mbed.commit("2020-01-01");
    write(esp.dir / "components/lwip/include/lwip/lwip/arch.h", code("errno", 14));
    write(esp.dir / "components/lwip/core/udp.c", esp_code);
    esp.commit("2020-01-01");
    write(badvpn.dir / "lwip/src/include/lwip/arch.h", code("errno", 14));
    write(badvpn.dir / "lwip/src/core/ip.c", vpn_code);
    badvpn.commit("2020-01-01");
    write(jpeg.dir / "jcapimin.c", jpeg_code);
    write(jpeg.dir / "win/jsimdcfg.inc", settings);
    std::string computer = "#define JPEG_LIB_VERSION 62\n";
    for (int i = 0; i < 20; ++i) computer += "#define HAVE_PART_" + std::to_string(i) + "_OF_JPEG 1\n";
    write(jpeg.dir / "win/jconfig.h", computer);
    jpeg.commit("2020-01-01");
    std::string options, sizes = "#ifndef FTCONFIG_H_\n#define FTCONFIG_H_\n#undef HAVE_FCNTL_H\n#define SIZEOF_LONG 4\n";
    for (int i = 0; i < 30; ++i) {
        options += "#define FT_CONFIG_OPTION_" + std::to_string(i) + "\n";
        sizes += "#define FT_PART_" + std::to_string(i) + "( x )  FT_HALF( x, " + std::to_string(i) + " )\n";
    }
    write(font.dir / "include/freetype/config/ftoption.h", options);
    write(font.dir / "builds/vms/ftconfig.h", sizes + "#endif\n");
    font.commit("2020-01-01");
    write(work / "real/libraries.txt",
          recipe("hiredis", redis.dir) + recipe("libjpeg-turbo", jpeg.dir) + recipe("FreeType", font.dir) +
              recipe("zlib-ng", ng.dir) + recipe("p7zip", p7zip.dir) + recipe("minizip-ng", zip.dir) +
              recipe("RetroArch", retro.dir) + recipe("Mbed OS", mbed.dir) +
              recipe("ESP-IDF", esp.dir) + recipe("lwIP (BadVPN)", badvpn.dir));
    Result b = run(q(builder) + " --recipes " + q(work / "real/libraries.txt") + " --cache " + q(work / "cache") + " --out " +
                   q(work / "tiny.dat"));
    check(b.code == 0, "data from the real recipes: " + b.out);

    // nginx's queue, OSS-Fuzz's test for zlib, a header of zstd's program that lz4 has too,
    // Mbed TLS as RetroArch has it, Linux's error numbers, an older file that minizip-ng
    // started from, and OpenSSH's checksum, which has a table everybody has.
    write(project("others") / "unzip/ioapi_mem.c", edit_of(code("memory", 14)));
    write(project("others") / "openssh/crc32.c", "#include \"includes.h\"\nstatic " + table + "};\nu_int32_t ssh_crc32(const u_char *data, u_int32_t size) { return table[size]; }\n");
    write(project("others") / "core/ngx_queue.h", edit_of(code("queue", 14)));
    write(project("others") / "tests/compress_fuzzer.c", edit_of(code("fuzzer", 14)));
    write(project("others") / "programs/platform.h", edit_of(code("platform", 14)));
    write(project("others") / "mbedtls/include/mbedtls/threading.h", edit_of(code("threading", 14)));
    write(project("others") / "include/linux/errno.h", edit_of(code("errno", 14)));
    Result r = scan(project("others"), "--all");
    check(r.code == 0 && r.has("no library copy found"), "files that libraries have from elsewhere: " + r.out);

    replace(settings, "SETTING_9 63", "SETTING_9 64");
    write(project("camera") / "jpeg/jcapimin.c", jpeg_code);
    write(project("camera") / "jpeg/include/jsimdcfg.inc", settings);
    r = scan(project("camera"));
    check(r.code == 0 && r.has("1 as upstream") && r.has("1 made by the build"), "libjpeg-turbo's settings from the build: " + r.out);
    // Somebody's settings for Linux are closest to the ones for Windows.
    replace(computer, "#define HAVE_PART_7_OF_JPEG 1\n", "#undef HAVE_PART_7_OF_JPEG\n");
    write(project("camera") / "jpeg/jconfig.linux.h", computer);
    r = scan(project("camera"));
    check(r.code == 0 && r.has("1 as upstream, 1 made by the build"), "settings for another computer: " + r.out);

    replace(sizes, "#undef HAVE_FCNTL_H\n#define SIZEOF_LONG 4\n", "#define HAVE_FCNTL_H 1\n#define SIZEOF_LONG 8\n");
    write(project("fonts") / "ftconfig.h", sizes + "#endif\n");
    write(project("fonts") / "ftoption.h", options + "#define FT_CONFIG_OPTION_USE_PNG\n");
    r = scan(project("fonts"));
    check(r.code == 0 && r.has("2 made by the build"), "what FreeType's configure writes: " + r.out);
    replace(options, "#define FT_CONFIG_OPTION_7\n", "#undef FT_CONFIG_OPTION_7\n");
    write(project("fonts") / "ftoption.h", options);
    r = scan(project("fonts"));
    check(r.code == 1 && r.has("ftoption.h: changed"), "an option of FreeType turned off by hand: " + r.out);
}

} // namespace

int main(int argc, char** argv) try {
    if (argc != 4) {
        std::cerr << "usage: rscopied-test RSCOPIED RSCOPIED-BUILD LIBRARIES.TXT\n";
        return 2;
    }
    program = argv[1];
    builder = argv[2];
    recipes = argv[3];
    work = fs::temp_directory_path() / ("rscopied-test-" + std::to_string(std::random_device{}()));
    fs::create_directories(work);
    test_units();
    test_long_files();
    test_diff();
    test_versions();
    test_merge();
    test_copies();
    test_carry();
    test_learn();
    test_hostile();
    test_recipes();
    if (failures) {
        std::cerr << failures << " failed, files left in " << work.string() << "\n";
        return 1;
    }
    fs::remove_all(work);
    std::cout << "all passed\n";
} catch (const std::exception& e) {
    std::cerr << "rscopied-test: " << e.what() << "\n";
    return 1;
}

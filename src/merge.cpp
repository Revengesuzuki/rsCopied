// SPDX-License-Identifier: GPL-3.0-or-later
#include "merge.hpp"

#include <algorithm>
#include <unordered_map>
#include <unordered_set>

#include "diff.hpp"
#include "units.hpp"

namespace rsc {
namespace {

constexpr std::uint32_t kGap = 3;       // conflicts with no more lines than this between them become one
constexpr std::size_t kTelling = 10;    // letters before a line says that two places have the same edit

using Ids = std::vector<std::uint64_t>;

struct Line {
    std::string_view text;
    int end = 0;                        // 0 none, 1 "\n", 2 "\r\n"
};

std::vector<Line> split(std::string_view s) {
    std::vector<Line> out;
    while (!s.empty()) {
        const std::size_t p = s.find('\n');
        if (p == std::string_view::npos) {
            out.push_back({s, 0});
            break;
        }
        const bool dos = p > 0 && s[p - 1] == '\r';
        out.push_back({s.substr(0, p - dos), dos ? 2 : 1});
        s.remove_prefix(p + 1);
    }
    return out;
}

// 1 or 2 if all lines end like that, 0 if they do not agree or there is none.
int common_end(std::string_view s) {
    int end = 0;
    for (std::size_t p = 0; (p = s.find('\n', p)) != std::string_view::npos; ++p) {
        const int e = p > 0 && s[p - 1] == '\r' ? 2 : 1;
        if (end && e != end) return 0;
        end = e;
    }
    return end;
}

std::string_view bare(std::string_view s) {
    const std::size_t a = s.find_first_not_of(" \t"), b = s.find_last_not_of(" \t");
    return a == std::string_view::npos ? std::string_view() : s.substr(a, b + 1 - a);
}

bool letter(char c) {
    return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_' || static_cast<unsigned char>(c) >= 0x80;
}

// The line without the blanks that a formatter puts in or takes out.
std::string tight(std::string_view s) {
    std::string out;
    const bool directive = !bare(s).empty() && bare(s)[0] == '#';
    char quote = 0;
    bool gap = false;
    for (std::size_t i = 0; i < s.size(); ++i) {
        const char c = s[i];
        if (quote) {
            out += c;
            if (c == '\\' && i + 1 < s.size()) out += s[++i];
            else if (c == quote) quote = 0;
            continue;
        }
        if (c == ' ' || c == '\t') {
            gap = true;
            continue;
        }
        if (gap && !out.empty() && (directive ? out != "#" : (letter(out.back()) && letter(c)) || out.back() == c)) out += ' ';
        gap = false;
        if (c == '"' || c == '\'') quote = c;
        out += c;
    }
    return out;
}

// The words and signs of some lines, and which of them start a line.
struct Words {
    std::vector<std::uint64_t> all;
    std::vector<std::uint32_t> line;    // for each the line it is in
    std::uint32_t end = 0;              // the line behind the last one

    Words(const std::vector<Line>& from, std::uint32_t first, std::uint32_t last) : end(last) {
        for (std::uint32_t i = first; i < last; ++i) {
            const std::string_view s = from[i].text;
            const bool directive = !bare(s).empty() && bare(s)[0] == '#';
            for (std::size_t k = 0; k < s.size();) {
                std::size_t n = k + 1;
                if (letter(s[k]))
                    while (n < s.size() && letter(s[n])) ++n;
                // Blanks count in strings, and "#define A (x)" is not "#define A(x)".
                if (s[k] == '"' || s[k] == '\'') {
                    while (n < s.size() && s[n] != s[k]) n += s[n] == '\\' ? 2 : 1;
                    n = std::min(n + 1, s.size());
                } else if (directive && s[k] == ' ' && n < s.size() && s[n] == '(') {
                    ++n;
                }
                if (n - k > 1 || (s[k] != ' ' && s[k] != '\t')) all.push_back(hash_bytes(s.substr(k, n - k))), line.push_back(i);
                k = n;
            }
        }
    }
    bool starts(std::size_t i) const { return i == all.size() || i == 0 || line[i] != line[i - 1]; }
    std::uint32_t at(std::size_t i) const { return i == all.size() ? end : line[i]; }
};

// A formatter moves brackets to lines of their own, so lines are not enough to tell an
// edit from other blanks. Puts the lines of the old release into mine where nothing but
// blanks differs. Returns how many lines that were. If the file would not mean the same
// any more, it stays as it is. lines says which line of the project's file each one is.
std::uint32_t undo_layout(const std::vector<Line>& base, std::vector<Line>& mine, std::vector<std::uint32_t>& lines, std::string_view text) {
    std::unordered_map<std::string, std::uint64_t> known;
    auto ids = [&](const std::vector<Line>& all) {
        Ids out;
        out.reserve(all.size());
        for (const Line& l : all) out.push_back(known.try_emplace(tight(l.text), known.size()).first->second);
        return out;
    };
    const Ids bi = ids(base), mi = ids(mine);
    std::vector<Line> out;
    std::vector<std::uint32_t> from;
    std::uint32_t changed = 0;
    auto take_old = [&](std::uint32_t a, std::uint32_t a1, std::uint32_t b, std::uint32_t b1) {
        const std::uint32_t first = b;
        for (std::uint32_t i = a; i < a1; ++i) {
            out.push_back(base[i]);
            from.push_back(lines.empty() ? 1 : lines[std::min<std::size_t>(std::min(b, b1 > first ? b1 - 1 : b), lines.size() - 1)]);
            if (b < b1) ++b;
        }
        bool same = a1 - a == b1 - first;
        for (std::uint32_t i = 0; same && i < a1 - a; ++i) same = base[a + i].text == mine[first + i].text;
        if (!same) changed += std::max<std::uint32_t>(b1 - first, 1);
    };
    std::uint32_t i = 0, j = 0;
    std::vector<Hunk> hunks = diff(bi, mi);
    hunks.push_back({static_cast<std::uint32_t>(bi.size()), static_cast<std::uint32_t>(bi.size()), static_cast<std::uint32_t>(mi.size()),
                     static_cast<std::uint32_t>(mi.size())});
    for (const Hunk& h : hunks) {
        for (; i < h.a0; ++i, ++j) take_old(i, i + 1, j, j + 1);
        // Cut the place wherever a line starts on both sides with the same word.
        const Words x(base, h.a0, h.a1), y(mine, h.b0, h.b1);
        std::uint32_t a = h.a0, b = h.b0;
        bool edited = false;
        auto cut = [&](std::uint32_t a1, std::uint32_t b1) {
            if (!edited) {
                take_old(a, a1, b, b1);
            } else {
                for (std::uint32_t k = b; k < b1; ++k) out.push_back(mine[k]), from.push_back(lines[k]);
            }
            a = a1;
            b = b1;
            edited = false;
        };
        std::size_t p = 0, q = 0;
        std::vector<Hunk> words = diff(x.all, y.all);
        words.push_back({static_cast<std::uint32_t>(x.all.size()), static_cast<std::uint32_t>(x.all.size()), static_cast<std::uint32_t>(y.all.size()),
                         static_cast<std::uint32_t>(y.all.size())});
        for (const Hunk& w : words) {
            for (;; ++p, ++q) {
                if ((p || q) && x.starts(p) && y.starts(q)) cut(x.at(p), y.at(q));
                if (p == w.a0) break;
            }
            edited = edited || w.a0 != w.a1 || w.b0 != w.b1;
            p = w.a1;
            q = w.b1;
        }
        cut(h.a1, h.b1);
        i = h.a1;
        j = h.b1;
    }
    if (!changed) return 0;
    std::string now;
    for (const Line& l : out) now.append(l.text).append("\n");
    const Source before = split_units(text), after = split_units(now);
    if (before.code != after.code || before.text != after.text) return 0;
    mine = std::move(out);
    lines = std::move(from);
    return changed;
}

struct Range {
    std::uint32_t from = 0, to = 0;
    std::uint32_t size() const { return to - from; }
};

// A place where the three sides do not all have the same lines.
struct Spot {
    enum Kind { mine_only, theirs_only, same, conflict } kind;
    Range mine, theirs;
    std::uint32_t removed = 0;          // lines of the base that the project does not have
};

Ids part(const Ids& v, Range r) { return {v.begin() + r.from, v.begin() + r.to}; }

// Lines in the middle of a conflict that both sides have are no part of it.
void refine(const Spot& s, const Ids& mine, const Ids& theirs, std::vector<Spot>& out) {
    const std::vector<Hunk> hunks = diff(part(mine, s.mine), part(theirs, s.theirs));
    if (hunks.empty()) {
        out.push_back(s);
        out.back().kind = Spot::same;
        return;
    }
    if (!s.mine.size() || !s.theirs.size()) return out.push_back(s);
    std::uint32_t removed = s.removed;
    for (const Hunk& h : hunks) {
        out.push_back({Spot::conflict,
                       {s.mine.from + h.a0, s.mine.from + h.a1},
                       {s.theirs.from + h.b0, s.theirs.from + h.b1},
                       removed});
        removed = 0;
    }
}

std::vector<Spot> spots(const Ids& base, const Ids& mine, const Ids& theirs) {
    const std::vector<Hunk> ours = diff(base, mine), news = diff(base, theirs);
    std::vector<Spot> out;
    std::size_t i = 0, j = 0;
    std::int64_t shift_mine = 0, shift_theirs = 0;  // from a line of the base to the same line there
    while (i < ours.size() || j < news.size()) {
        std::uint32_t from = UINT32_MAX;
        if (i < ours.size()) from = ours[i].a0;
        if (j < news.size()) from = std::min(from, news[j].a0);
        std::uint32_t to = from;
        const std::size_t i0 = i, j0 = j;
        const std::int64_t mine0 = shift_mine, theirs0 = shift_theirs;
        std::uint32_t removed = 0;
        // Changes that touch each other are looked at as one.
        for (bool more = true; more;) {
            more = false;
            if (i < ours.size() && ours[i].a0 <= to) {
                to = std::max(to, ours[i].a1);
                removed += ours[i].a1 - ours[i].a0;
                shift_mine = std::int64_t(ours[i].b1) - ours[i].a1;
                ++i;
                more = true;
            }
            if (j < news.size() && news[j].a0 <= to) {
                to = std::max(to, news[j].a1);
                shift_theirs = std::int64_t(news[j].b1) - news[j].a1;
                ++j;
                more = true;
            }
        }
        auto range = [&](std::int64_t a, std::int64_t b) { return Range{static_cast<std::uint32_t>(from + a), static_cast<std::uint32_t>(to + b)}; };
        Spot s{Spot::conflict, range(mine0, shift_mine), range(theirs0, shift_theirs), removed};
        if (i == i0) s.kind = Spot::theirs_only;
        if (j == j0) s.kind = Spot::mine_only;
        if (s.kind == Spot::conflict) refine(s, mine, theirs, out);
        else out.push_back(s);
    }
    return out;
}

bool letters(const std::vector<Line>& lines, std::uint32_t from, std::uint32_t to) {
    for (; from < to; ++from)
        for (char c : lines[from].text)
            if ((c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z')) return true;
    return false;
}

// Many small conflicts next to each other are harder to read than one.
void join(std::vector<Spot>& all, const std::vector<Line>& mine) {
    std::vector<Spot> out;
    for (const Spot& s : all) {
        if (!out.empty() && out.back().kind == Spot::conflict && s.kind == Spot::conflict &&
            (s.mine.from - out.back().mine.to <= kGap || !letters(mine, out.back().mine.to, s.mine.from))) {
            out.back().mine.to = s.mine.to;
            out.back().theirs.to = s.theirs.to;
            out.back().removed += s.removed;
        } else {
            out.push_back(s);
        }
    }
    all = std::move(out);
}

class Writer {
public:
    explicit Writer(int end) : end_(end) {}
    std::string text;
    std::uint32_t line = 1;

    void put(const std::vector<Line>& from, Range r) {
        for (std::uint32_t i = r.from; i < r.to; ++i) put(from[i].text, from[i].end);
    }
    void put(std::string_view s, int end) {
        finish();
        text += s;
        open_ = end == 0;
        if (end) text += (end_ ? end_ : end) == 2 ? "\r\n" : "\n";
        ++line;
    }
    // A line without an end cannot have another one behind it.
    void finish() {
        if (open_) text += end_ == 2 ? "\r\n" : "\n";
        open_ = false;
    }

private:
    int end_;
    bool open_ = false;
};

} // namespace

Merged merge_lines(std::string_view base, std::string_view mine, std::string_view theirs,
             const std::string& mine_name, const std::string& theirs_name, bool code) {
    const std::vector<Line> b = split(base), t = split(theirs);
    std::vector<Line> m = split(mine);
    const int end = common_end(mine);
    Merged out;
    std::vector<std::uint32_t> lines(m.size());
    for (std::uint32_t i = 0; i < lines.size(); ++i) lines[i] = i + 1;
    if (code) out.layout = undo_layout(b, m, lines, mine);
    lines.push_back(lines.empty() ? 1 : lines.back() + 1);
    std::unordered_map<std::string_view, std::uint64_t> known;
    auto ids = [&](const std::vector<Line>& lines) {
        Ids out;
        out.reserve(lines.size());
        for (const Line& l : lines) out.push_back(known.try_emplace(l.text, known.size()).first->second);
        return out;
    };
    const Ids bi = ids(b), mi = ids(m), ti = ids(t);
    std::vector<Spot> all = spots(bi, mi, ti);
    join(all, m);

    std::unordered_set<std::string_view> old_lines, new_lines;
    if (std::any_of(all.begin(), all.end(), [](const Spot& s) { return s.kind == Spot::mine_only; })) {
        for (const Line& l : b) old_lines.insert(bare(l.text));
        for (const Line& l : t) new_lines.insert(bare(l.text));
    }

    Writer w(end);
    std::uint32_t at = 0;
    for (const Spot& s : all) {
        w.put(t, {at, s.theirs.from});
        at = s.theirs.to;
        MergePart p;
        p.line = w.line;
        p.mine = lines[s.mine.from];
        p.added = s.mine.size();
        p.removed = s.removed;
        switch (s.kind) {
        case Spot::theirs_only:
            w.put(t, s.theirs);
            continue;
        case Spot::same:
            p.kind = MergePart::theirs_too;
            w.put(t, s.theirs);
            break;
        case Spot::mine_only: {
            std::size_t telling = 0, there = 0;
            for (std::uint32_t i = s.mine.from; i < s.mine.to; ++i) {
                const std::string_view l = bare(m[i].text);
                if (l.size() < kTelling || old_lines.count(l)) continue;
                ++telling;
                there += new_lines.count(l);
            }
            p.twice = telling && there == telling;
            w.put(m, s.mine);
            break;
        }
        case Spot::conflict:
            p.kind = MergePart::conflict;
            w.put("<<<<<<< " + mine_name, 1);
            w.put(m, s.mine);
            w.put("=======", 1);
            w.put(t, s.theirs);
            w.put(">>>>>>> " + theirs_name, 1);
            break;
        }
        out.parts.push_back(p);
    }
    w.put(t, {at, static_cast<std::uint32_t>(t.size())});
    out.text = std::move(w.text);
    return out;
}

std::string with_line_ends(std::string_view theirs, std::string_view mine) {
    const int end = common_end(mine);
    if (!end || common_end(theirs) == end) return std::string(theirs);
    const std::vector<Line> t = split(theirs);
    Writer w(end);
    w.put(t, {0, static_cast<std::uint32_t>(t.size())});
    return std::move(w.text);
}

} // namespace rsc

// SPDX-License-Identifier: GPL-3.0-or-later
#include "data.hpp"

#include "units.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <map>
#include <stdexcept>

namespace rsc {
namespace {

constexpr std::string_view kMagic = "rsCopied data 2\n";

[[noreturn]] void damaged() { throw std::runtime_error("the data file is damaged"); }

void put(std::string& o, std::uint64_t v) {
    while (v >= 0x80) {
        o += static_cast<char>(v | 0x80);
        v >>= 7;
    }
    o += static_cast<char>(v);
}
void put_signed(std::string& o, std::int64_t v) {
    put(o, (static_cast<std::uint64_t>(v) << 1) ^ static_cast<std::uint64_t>(v >> 63));
}
void put(std::string& o, std::string_view s) {
    put(o, s.size());
    o += s;
}
void put_fixed(std::string& o, std::uint64_t v, int bytes) {
    for (int i = 0; i < bytes; ++i) o += static_cast<char>(v >> (8 * i));
}

struct Reader {
    std::string_view s;
    std::size_t p = 0;

    std::uint64_t num() {
        std::uint64_t v = 0;
        for (int shift = 0; shift < 64; shift += 7) {
            if (p >= s.size()) damaged();
            auto c = static_cast<unsigned char>(s[p++]);
            v |= static_cast<std::uint64_t>(c & 0x7f) << shift;
            if (!(c & 0x80)) return v;
        }
        damaged();
    }
    std::int64_t signed_num() {
        std::uint64_t v = num();
        return static_cast<std::int64_t>(v >> 1) ^ -static_cast<std::int64_t>(v & 1);
    }
    std::uint32_t num32() {
        std::uint64_t v = num();
        if (v > UINT32_MAX) damaged();
        return static_cast<std::uint32_t>(v);
    }
    // A count of things that take at least one byte each.
    std::size_t count() {
        std::uint64_t v = num();
        if (v > s.size() - p) damaged();
        return static_cast<std::size_t>(v);
    }
    std::string_view text() {
        std::size_t n = count();
        p += n;
        return s.substr(p - n, n);
    }
    std::uint64_t fixed(int bytes) {
        if (s.size() - p < static_cast<std::size_t>(bytes)) damaged();
        std::uint64_t v = 0;
        for (int i = 0; i < bytes; ++i)
            v |= static_cast<std::uint64_t>(static_cast<unsigned char>(s[p++])) << (8 * i);
        return v;
    }
};

// The days in a file are stored as steps from one to the next.
std::int32_t next_day(Reader& r, std::int32_t day) {
    const std::int64_t step = r.signed_num();
    if (step < -10000000 || step > 10000000 || day + step < -10000000 || day + step > 10000000) damaged();
    return static_cast<std::int32_t>(day + step);
}

// Walks one version's edits. keep(n) copies n units of the base, drop(n) skips
// them and add(first, n) inserts n consecutive unit ids.
template <class Keep, class Drop, class Add>
void walk(std::string_view bytes, std::size_t at, Keep keep, Drop drop, Add add) {
    Reader r{bytes, at};
    std::uint32_t next = 0;
    for (std::size_t n = r.count(); n-- > 0;) {
        keep(r.num32());
        drop(r.num32());
        for (std::size_t k = r.count(); k-- > 0;) {
            const std::int64_t step = r.signed_num();
            if (step > UINT32_MAX || step < -std::int64_t(UINT32_MAX)) damaged();
            const std::int64_t first = static_cast<std::int64_t>(next) + step;
            std::uint32_t len = r.num32();
            if (first < 0 || first + len > UINT32_MAX) damaged();
            add(static_cast<std::uint32_t>(first), len);
            next = static_cast<std::uint32_t>(first) + len;
        }
    }
}

std::vector<std::uint32_t> apply(const Library& lib, const Version& v,
                                 const std::vector<std::uint32_t>* base) {
    static const std::vector<std::uint32_t> none;
    const auto& b = base ? *base : none;
    std::vector<std::uint32_t> out;
    if (v.size > (1u << 28)) damaged();
    out.reserve(v.size);
    std::size_t p = 0;
    walk(
        lib.bytes, v.edits,
        [&](std::uint32_t n) {
            if (n > b.size() - p) damaged();
            out.insert(out.end(), b.begin() + p, b.begin() + p + n);
            p += n;
        },
        [&](std::uint32_t n) {
            if (n > b.size() - p) damaged();
            p += n;
        },
        [&](std::uint32_t first, std::uint32_t n) {
            if (std::uint64_t(first) + n > lib.units.size() || out.size() + n > v.size) damaged();
            for (std::uint32_t i = 0; i < n; ++i) out.push_back(first + i);
        });
    out.insert(out.end(), b.begin() + p, b.end());
    if (out.size() != v.size) damaged();
    return out;
}

bool version_char(char c) {
    return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '.' ||
           c == '-' || c == '+' || c == '_';
}

std::string macro_value(std::string_view text, std::string_view name) {
    for (std::size_t p = 0; (p = text.find(name, p)) != std::string_view::npos; p += name.size()) {
        std::size_t e = p + name.size();
        if (p < 8 || e >= text.size() || (text[e] != ' ' && text[e] != '\t')) continue;
        std::size_t q = text.find_last_not_of(" \t", p - 1);
        if (q == std::string_view::npos || q < 5 || q == p - 1 || text.substr(q - 5, 6) != "define") continue;
        while (e < text.size() && (text[e] == ' ' || text[e] == '\t' || text[e] == '(')) ++e;
        std::size_t stop = e;
        if (e < text.size() && text[e] == '"') {
            stop = text.find_first_of("\"\n", ++e);
            if (stop == std::string_view::npos) return {};
        } else {
            while (stop < text.size() && version_char(text[stop])) ++stop;
        }
        return std::string(text.substr(e, stop - e));
    }
    return {};
}

} // namespace

std::string stated_version(const VersionRule& rule, std::string_view file, std::string_view text) {
    if (rule.file != "*" && rule.file != file) return {};
    if (!rule.after.empty()) {
        std::size_t p = text.find(rule.after);
        // It is a heading, so do not go looking through the whole file.
        if (p == std::string_view::npos || p > 4000) return {};
        if (!rule.macros.empty()) return rule.macros[0];
        p += rule.after.size();
        std::size_t e = p;
        while (e < text.size() && version_char(text[e])) ++e;
        while (e > p && text[e - 1] == '.') --e;
        return std::string(text.substr(p, e - p));
    }
    std::string out;
    for (const std::string& m : rule.macros) {
        std::string v = macro_value(text, m);
        if (v.empty()) return {};
        out += (out.empty() ? "" : ".") + v;
    }
    return out;
}

std::string stated_version(const std::vector<VersionRule>& rules, std::string_view file,
                           std::string_view text) {
    for (const VersionRule& r : rules)
        if (std::string v = stated_version(r, file, text); v.find_first_of("0123456789") != std::string::npos) return v;
    return {};
}

std::optional<std::uint32_t> Library::version_at(const UpstreamFile& f, std::uint32_t release) const {
    for (const ReleaseRun& r : f.runs)
        if (release >= r.first && release - r.first < r.count) return r.version;
    return std::nullopt;
}

void Library::each_version(
    const UpstreamFile& f,
    const std::function<void(std::uint32_t, const std::vector<std::uint32_t>&)>& fn) const {
    std::vector<std::int32_t> last(f.versions.size(), -1);
    for (std::size_t i = 0; i < f.versions.size(); ++i)
        if (f.versions[i].base >= 0) last[f.versions[i].base] = static_cast<std::int32_t>(i);
    std::map<std::int32_t, std::vector<std::uint32_t>> live;
    for (std::size_t i = 0; i < f.versions.size(); ++i) {
        const Version& v = f.versions[i];
        auto seq = apply(*this, v, v.base >= 0 ? &live.at(v.base) : nullptr);
        fn(static_cast<std::uint32_t>(i), seq);
        if (v.base >= 0 && last[v.base] == static_cast<std::int32_t>(i)) live.erase(v.base);
        if (last[i] >= 0) live.emplace(static_cast<std::int32_t>(i), std::move(seq));
    }
}

std::vector<std::uint32_t> Library::version_units(const UpstreamFile& f, std::uint32_t version) const {
    std::vector<std::uint32_t> chain;
    for (std::int32_t v = static_cast<std::int32_t>(version); v >= 0; v = f.versions[v].base)
        chain.push_back(static_cast<std::uint32_t>(v));
    std::vector<std::uint32_t> seq;
    for (std::size_t i = chain.size(); i-- > 0;)
        seq = apply(*this, f.versions[chain[i]], i + 1 < chain.size() ? &seq : nullptr);
    return seq;
}

void Library::each_added_run(const UpstreamFile& f,
                             const std::function<void(std::uint32_t, std::uint32_t)>& fn) const {
    for (const Version& v : f.versions)
        walk(
            bytes, v.edits, [](std::uint32_t) {}, [](std::uint32_t) {},
            [&](std::uint32_t first, std::uint32_t n) {
                if (std::uint64_t(first) + n > units.size()) damaged();
                fn(first, n);
            });
}

std::string encode_edits(const std::vector<Hunk>& hunks, const std::vector<std::uint32_t>& to) {
    std::string o;
    put(o, hunks.size());
    std::uint32_t at = 0, next = 0;
    for (const Hunk& h : hunks) {
        put(o, h.a0 - at);
        put(o, h.a1 - h.a0);
        at = h.a1;
        std::vector<std::pair<std::uint32_t, std::uint32_t>> runs;
        for (std::uint32_t j = h.b0; j < h.b1; ++j) {
            if (!runs.empty() && runs.back().first + runs.back().second == to[j]) ++runs.back().second;
            else runs.push_back({to[j], 1});
        }
        put(o, runs.size());
        for (auto [first, n] : runs) {
            put_signed(o, static_cast<std::int64_t>(first) - next);
            put(o, n);
            next = first + n;
        }
    }
    return o;
}

std::string write_data(const Data& d) {
    std::string o(kMagic);
    put_signed(o, d.day);
    put(o, d.libraries.size());
    for (const Library& lib : d.libraries) {
        put(o, std::string_view(lib.name));
        put(o, std::string_view(lib.home));
        put(o, std::string_view(lib.browse));
        put(o, std::string_view(lib.browse_commit));
        put(o, lib.overlay ? 2 : lib.fork ? 1 : 0);
        put(o, lib.rules.size());
        for (const VersionRule& r : lib.rules) {
            put(o, std::string_view(r.file));
            put(o, std::string_view(r.after));
            put(o, r.macros.size());
            for (const auto& m : r.macros) put(o, std::string_view(m));
        }
        put(o, lib.settings.size());
        for (const Setting& s : lib.settings) {
            put(o, std::string_view(s.file));
            put_fixed(o, s.from, 8);
            put_fixed(o, s.to, 8);
        }
        put(o, lib.releases.size());
        std::int32_t day = 0;
        for (const Release& r : lib.releases) {
            put(o, std::string_view(r.tag));
            put(o, std::string_view(r.label));
            put_signed(o, r.day - day);
            day = r.day;
        }
        put(o, lib.strings.size());
        for (const auto& s : lib.strings) put(o, std::string_view(s));
        put(o, lib.units.size());
        for (std::uint64_t u : lib.units) put_fixed(o, u, kUnitBytes);
        put(o, lib.borrowed.size());
        std::uint32_t before = 0;
        for (std::uint32_t u : lib.borrowed) {
            put(o, u - before);
            before = u;
        }
        put(o, lib.files.size());
        std::size_t edits = 0;
        for (const UpstreamFile& f : lib.files) {
            put(o, std::string_view(f.path));
            put(o, f.built + 2 * f.theirs);
            put(o, f.versions.size());
            day = 0;
            for (const Version& v : f.versions) {
                put_signed(o, v.base);
                put(o, v.size);
                put_fixed(o, v.code, 8);
                put(o, v.texts.size());
                for (std::uint32_t t : v.texts) put_fixed(o, t, 4);
                put(o, std::string_view(v.commit));
                put_signed(o, v.day - day);
                day = v.day;
                put(o, v.stated);
                put(o, v.path);
                put(o, v.edits - edits);
                edits = v.edits;
            }
            put(o, f.runs.size());
            std::uint32_t at = 0;
            for (const ReleaseRun& r : f.runs) {
                put(o, r.first - at);
                put(o, r.count);
                put(o, r.version);
                put(o, r.path);
                at = r.first + r.count;
            }
        }
        put(o, std::string_view(lib.bytes));
    }
    put_fixed(o, hash_bytes(o), 8);
    return o;
}

Data read_data(std::string bytes) {
    std::string_view all = bytes;
    if (all.substr(0, kMagic.size()) != kMagic)
        throw std::runtime_error("this is not a data file this version of rscopied can read");
    if (all.size() < kMagic.size() + 8) damaged();
    Reader tail{all, all.size() - 8};
    if (tail.fixed(8) != hash_bytes(all.substr(0, all.size() - 8))) damaged();

    Reader r{all.substr(0, all.size() - 8), kMagic.size()};
    Data d;
    d.day = next_day(r, 0);
    d.libraries.resize(r.count());
    for (Library& lib : d.libraries) {
        lib.name = r.text();
        lib.home = r.text();
        lib.browse = r.text();
        lib.browse_commit = r.text();
        const std::uint64_t kind = r.num();
        lib.fork = kind != 0;
        lib.overlay = kind == 2;
        lib.rules.resize(r.count());
        for (VersionRule& v : lib.rules) {
            v.file = r.text();
            v.after = r.text();
            v.macros.resize(r.count());
            for (auto& m : v.macros) m = r.text();
        }
        lib.settings.resize(r.count());
        for (Setting& s : lib.settings) {
            s.file = r.text();
            s.from = r.fixed(8);
            s.to = r.fixed(8);
        }
        lib.releases.resize(r.count());
        std::int32_t day = 0;
        for (Release& v : lib.releases) {
            v.tag = r.text();
            v.label = r.text();
            v.day = day = next_day(r, day);
        }
        lib.strings.resize(r.count());
        for (auto& s : lib.strings) s = r.text();
        lib.units.resize(r.count());
        for (auto& u : lib.units) u = r.fixed(kUnitBytes);
        lib.borrowed.resize(r.count());
        std::uint32_t before = 0;
        for (auto& u : lib.borrowed) {
            u = before += r.num32();
            if (u >= lib.units.size()) damaged();
        }
        lib.files.resize(r.count());
        std::size_t edits = 0;
        for (UpstreamFile& f : lib.files) {
            f.path = r.text();
            std::uint64_t kind = r.num();
            f.built = kind & 1;
            f.theirs = kind & 2;
            f.versions.resize(r.count());
            if (f.versions.empty()) damaged();
            day = 0;
            for (std::size_t i = 0; i < f.versions.size(); ++i) {
                Version& v = f.versions[i];
                v.base = static_cast<std::int32_t>(r.signed_num());
                if (v.base < -1 || v.base >= static_cast<std::int32_t>(i)) damaged();
                v.size = r.num32();
                v.code = r.fixed(8);
                v.texts.resize(r.count());
                for (auto& t : v.texts) t = static_cast<std::uint32_t>(r.fixed(4));
                v.commit = r.text();
                v.day = day = next_day(r, day);
                v.stated = r.num32();
                v.path = r.num32();
                if (v.stated >= lib.strings.size() || v.path >= lib.strings.size()) damaged();
                v.edits = edits += r.num();
            }
            f.runs.resize(r.count());
            std::uint32_t at = 0;
            for (ReleaseRun& v : f.runs) {
                v.first = at + r.num32();
                v.count = r.num32();
                v.version = r.num32();
                v.path = r.num32();
                at = v.first + v.count;
                if (v.version >= f.versions.size() || v.path >= lib.strings.size() || at > lib.releases.size() || at < v.first) damaged();
            }
        }
        lib.bytes = r.text();
    }
    if (r.p != r.s.size()) damaged();
    return d;
}

bool natural_less(std::string_view a, std::string_view b) {
    std::size_t i = 0, j = 0;
    auto digit = [](char c) { return c >= '0' && c <= '9'; };
    while (i < a.size() && j < b.size()) {
        if (digit(a[i]) && digit(b[j])) {
            std::size_t x = 0, y = 0;
            while (i < a.size() && digit(a[i])) x = x * 10 + static_cast<std::size_t>(a[i++] - '0');
            while (j < b.size() && digit(b[j])) y = y * 10 + static_cast<std::size_t>(b[j++] - '0');
            if (x != y) return x < y;
        } else if (a[i] != b[j]) {
            return a[i] < b[j];
        } else {
            ++i, ++j;
        }
    }
    return a.size() - i < b.size() - j;
}

bool is_candidate(std::string_view label, std::string* base) {
    auto letter = [](char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); };
    std::string low(label);
    for (char& c : low)
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    std::size_t at = std::string::npos;
    for (const char* s : {"alpha", "beta", "pre", "rc"})
        for (std::size_t p = 0; (p = low.find(s, p)) != std::string::npos; ++p)
            if (p > 0 && !letter(low[p - 1])) at = std::min(at, p);
    const bool found = at != std::string::npos;
    if (base) {
        *base = label.substr(0, at);
        while (found && !base->empty() && !(base->back() >= '0' && base->back() <= '9')) base->pop_back();
    }
    return found;
}

std::string format_day(std::int32_t day) {
    std::chrono::year_month_day d{std::chrono::sys_days{std::chrono::days{day}}};
    char b[32];
    std::snprintf(b, sizeof b, "%04d-%02u-%02u", static_cast<int>(d.year()),
                  static_cast<unsigned>(d.month()), static_cast<unsigned>(d.day()));
    return b;
}

std::int32_t parse_day(std::string_view iso) {
    int y = 0;
    unsigned m = 0, d = 0;
    if (std::sscanf(std::string(iso).c_str(), "%d-%u-%u", &y, &m, &d) != 3) return 0;
    std::chrono::year_month_day v{std::chrono::year{y}, std::chrono::month{m}, std::chrono::day{d}};
    return v.ok() ? static_cast<std::int32_t>(std::chrono::sys_days{v}.time_since_epoch().count()) : 0;
}

} // namespace rsc

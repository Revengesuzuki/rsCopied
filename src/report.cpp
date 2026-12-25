// SPDX-License-Identifier: GPL-3.0-or-later
#include "report.hpp"

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <set>

namespace rsc {
namespace {

const UpstreamFile& upstream(const Copy& c, const FileMatch& m) { return c.library->files[m.file]; }
const Version& version(const Copy& c, const FileMatch& m) { return upstream(c, m).versions[m.version]; }

bool released(const Copy& c, const FileMatch& m) {
    const auto& runs = upstream(c, m).runs;
    return std::any_of(runs.begin(), runs.end(), [&](const ReleaseRun& r) { return r.version == m.version; });
}

bool in_copy_release(const Copy& c, const FileMatch& m) {
    return std::any_of(c.releases.begin(), c.releases.end(),
                       [&](std::uint32_t r) { return c.library->version_at(upstream(c, m), r) == m.version; });
}

// The best name for the upstream version of one file.
std::string origin(const Copy& c, const FileMatch& m) {
    const Library& lib = *c.library;
    const Version& v = version(c, m);
    const auto& runs = upstream(c, m).runs;
    auto label = [&](std::uint32_t r) { return lib.releases[r].label; };
    if (in_copy_release(c, m)) return label(c.releases.back());
    std::uint32_t first = UINT32_MAX, last = 0;
    for (const ReleaseRun& r : runs)
        if (r.version == m.version) {
            first = std::min(first, r.first);
            last = std::max(last, r.first + r.count - 1);
        }
    if (first != UINT32_MAX) return first == last ? label(first) : label(first) + " to " + label(last);
    std::string s = lib.strings[v.stated];
    std::string at = v.commit.empty() ? "" : "commit " + v.commit + ", " + format_day(v.day);
    if (s.empty()) return at;
    return at.empty() ? s : s + " (" + at + ")";
}

std::string copy_version(const Copy& c) {
    const Library& lib = *c.library;
    if (!c.releases.empty()) {
        auto name = [&](std::uint32_t r) {
            const Release& x = lib.releases[r];
            return x.day ? x.label + " (" + format_day(x.day) + ")" : x.label;
        };
        if (c.releases.size() == 1) return name(c.releases[0]);
        return name(c.releases.front()) + " to " + name(c.releases.back());
    }
    // No release fits: name the version if all files agree on one.
    std::set<std::string> names;
    for (const FileMatch& m : c.files)
        if (m.state != State::part) names.insert(origin(c, m));
    if (names.size() == 1) return *names.begin();
    return names.empty() ? "" : "several versions";
}

std::string plural(std::size_t n, const std::string& one, std::string many = "") {
    return std::to_string(n) + " " + (n == 1 ? one : many.empty() ? one + "s" : many);
}

// Release candidates and side branches are not what "latest" should point to.
bool plain(const Release& r) {
    for (const char* s : {"-", "rc", "beta", "alpha", "pre"})
        if (r.label.find(s) != std::string::npos) return false;
    return true;
}

// The folder all files of a copy sit in.
std::string folder(const Copy& c) {
    std::string at;
    bool first = true;
    for (const FileMatch& m : c.files) {
        if (m.state == State::part) continue;
        std::string dir = m.path.substr(0, m.path.rfind('/') == std::string::npos ? 0 : m.path.rfind('/') + 1);
        if (first) at = dir;
        first = false;
        std::size_t n = 0;
        while (n < at.size() && n < dir.size() && at[n] == dir[n]) ++n;
        at.resize(n);
        at.resize(at.rfind('/') == std::string::npos ? 0 : at.rfind('/') + 1);
    }
    return at.empty() ? "." : at.substr(0, at.size() - 1);
}

std::string link(const Copy& c, const FileMatch& m) {
    const Library& lib = *c.library;
    const Version& v = version(c, m);
    std::string ref, s = lib.browse;
    for (const ReleaseRun& r : upstream(c, m).runs)
        if (r.version == m.version) ref = lib.releases[r.first + r.count - 1].tag;
    if (in_copy_release(c, m)) ref = lib.releases[c.releases.back()].tag;
    if (ref.empty()) {
        ref = v.commit;
        if (!lib.browse_commit.empty()) s = lib.browse_commit;
    }
    const std::string& path = v.path ? lib.strings[v.path] : upstream(c, m).path;
    for (auto [key, to] : {std::pair<std::string, std::string>{"{tag}", ref}, {"{path}", path}})
        if (std::size_t p = s.find(key); p != std::string::npos) s.replace(p, key.size(), to);
    return s;
}

std::string json(std::string_view s) {
    std::string o = "\"";
    for (char c : s) {
        if (c == '"' || c == '\\') {
            o += '\\';
            o += c;
        } else if (static_cast<unsigned char>(c) < 0x20) {
            char b[8];
            std::snprintf(b, sizeof b, "\\u%04x", c);
            o += b;
        } else {
            o += c;
        }
    }
    return o + "\"";
}

std::vector<std::string> lines_of(const std::filesystem::path& p) {
    std::ifstream f(p, std::ios::binary);
    std::vector<std::string> out;
    for (std::string l; std::getline(f, l);) out.push_back(std::move(l));
    return out;
}

std::string snippet(const std::vector<std::string>& lines, std::uint32_t n) {
    if (n == 0 || n > lines.size()) return {};
    std::string s;
    for (char c : lines[n - 1])
        if (static_cast<unsigned char>(c) >= 0x20 && c != 0x7f) s += c;
        else if (c == '\t') s += ' ';
    std::size_t b = s.find_first_not_of(' ');
    if (b == std::string::npos) return {};
    s = s.substr(b, 70);
    while (!s.empty() && (static_cast<unsigned char>(s.back()) & 0xc0) == 0x80) s.pop_back();
    if (!s.empty() && static_cast<unsigned char>(s.back()) >= 0xc0) s.pop_back();
    return s;
}

const char* state_name(State s) {
    switch (s) {
    case State::same: return "same";
    case State::layout: return "comments";
    case State::changed: return "changed";
    case State::part: return "part";
    }
    return "";
}

} // namespace

Totals count(const Scan& s) {
    Totals t;
    for (const Copy& c : s.copies) {
        bool whole = false;
        for (const FileMatch& m : c.files) {
            if (m.state == State::part) continue;
            whole = true;
            ++t.files;
            if (m.state == State::changed) ++t.changed;
            else if (!c.library->releases.empty() && !released(c, m)) ++t.unreleased;
        }
        t.copies += whole;
    }
    t.unread = s.unread.size();
    return t;
}

void print_text(std::ostream& o, const Data& d, const Scan& s, const std::filesystem::path& root, bool all) {
    constexpr std::size_t kEdits = 6;
    for (const Copy& c : s.copies) {
        const Library& lib = *c.library;
        std::size_t whole = 0, same = 0, layout = 0;
        for (const FileMatch& m : c.files) {
            whole += m.state != State::part;
            same += m.state == State::same;
            layout += m.state == State::layout;
        }
        if (whole) {
            o << folder(c) << ": " << lib.name << " " << copy_version(c) << "\n";
            o << "  " << plural(whole, "file") << ": " << same << " as upstream";
            if (layout) o << ", " << layout << " with other comments";
            if (whole > same + layout) o << ", " << whole - same - layout << " changed";
            o << "\n";
            const Release* latest = nullptr;
            std::size_t later = 0;
            for (std::size_t r = c.releases.empty() ? lib.releases.size() : c.releases.back() + 1; r < lib.releases.size(); ++r)
                if (plain(lib.releases[r])) latest = &lib.releases[r], ++later;
            if (latest)
                o << "  " << plural(later, "later release") << ", latest " << latest->label
                  << (latest->day ? " (" + format_day(latest->day) + ")" : "") << "\n";
        }
        for (const FileMatch& m : c.files) {
            if (m.state == State::part) {
                if (all)
                    o << m.path << ": holds " << lib.name << " code, closest to " << upstream(c, m).path << " "
                      << origin(c, m) << "\n";
                continue;
            }
            bool other = !c.releases.empty() && !in_copy_release(c, m);
            if (m.state != State::changed) {
                if (other) o << "  " << m.path << ": from " << origin(c, m) << "\n";
                else if (all) o << "  " << m.path << ": " << state_name(m.state) << "\n";
                continue;
            }
            o << "  " << m.path << ": changed, compared with " << origin(c, m) << "\n";
            auto lines = lines_of(root / m.path);
            std::size_t shown = 0;
            for (const Edit& e : m.edits) {
                if (!all && shown == kEdits) {
                    o << "    and " << plural(m.edits.size() - shown, "more place") << "\n";
                    break;
                }
                ++shown;
                o << "    " << e.line;
                if (e.last > e.line) o << "-" << e.last;
                o << ": ";
                if (e.added) {
                    o << (e.removed ? "replaced" : "added");
                    if (e.later_upstream) o << " (upstream has this later)";
                    if (std::string t = snippet(lines, e.line); !t.empty()) o << "  " << t;
                } else {
                    o << plural(e.removed, "upstream statement") << " missing before this line";
                }
                o << "\n";
            }
            o << "    upstream: " << link(c, m) << "\n";
        }
    }
    for (const std::string& u : s.unread) o << "not checked: " << u << "\n";

    Totals t = count(s);
    o << plural(s.files, "C/C++ file") << " looked at, " << (t.copies ? plural(t.copies, "library copy", "library copies") : "no library copy")
      << " found";
    if (t.copies) o << ", " << plural(t.changed, "changed file");
    if (t.unread) o << ", " << t.unread << " not checked";
    o << ". Known: " << plural(d.libraries.size(), "library", "libraries") << ", data from " << format_day(d.day) << ".\n";
}

void print_json(std::ostream& o, const Data& d, const Scan& s) {
    o << "{\"data\":" << json(format_day(d.day)) << ",\"files\":" << s.files << ",\"copies\":[";
    bool first = true;
    for (const Copy& c : s.copies) {
        const Library& lib = *c.library;
        o << (first ? "" : ",") << "\n{\"library\":" << json(lib.name) << ",\"folder\":" << json(folder(c)) << ",\"releases\":[";
        first = false;
        for (std::size_t i = 0; i < c.releases.size(); ++i)
            o << (i ? "," : "") << json(lib.releases[c.releases[i]].label);
        o << "],\"files\":[";
        for (std::size_t i = 0; i < c.files.size(); ++i) {
            const FileMatch& m = c.files[i];
            o << (i ? "," : "") << "\n {\"path\":" << json(m.path) << ",\"state\":\"" << state_name(m.state)
              << "\",\"upstream_path\":" << json(upstream(c, m).path) << ",\"upstream_version\":" << json(origin(c, m))
              << ",\"released\":" << (released(c, m) ? "true" : "false") << ",\"commit\":" << json(version(c, m).commit)
              << ",\"upstream_link\":" << json(link(c, m)) << ",\"states_version\":" << json(m.stated) << ",\"shared\":" << m.shared << ",\"units\":" << m.units
              << ",\"edits\":[";
            for (std::size_t k = 0; k < m.edits.size(); ++k) {
                const Edit& e = m.edits[k];
                o << (k ? "," : "") << "{\"line\":" << e.line << ",\"last\":" << e.last << ",\"added\":" << e.added
                  << ",\"removed\":" << e.removed << ",\"include_only\":" << (e.include_only ? "true" : "false")
                  << ",\"later_upstream\":" << (e.later_upstream ? "true" : "false") << "}";
            }
            o << "]}";
        }
        o << "]}";
    }
    o << "],\"not_checked\":[";
    for (std::size_t i = 0; i < s.unread.size(); ++i) o << (i ? "," : "") << json(s.unread[i]);
    o << "]}\n";
}

} // namespace rsc

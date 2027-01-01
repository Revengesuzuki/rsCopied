// SPDX-License-Identifier: GPL-3.0-or-later
#include "report.hpp"

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <map>
#include <optional>
#include <random>
#include <set>

#include "folders.hpp"
#include "units.hpp"

namespace rsc {
namespace {

// Length of the UTF-8 character at i, 0 if there is none.
std::size_t character(std::string_view s, std::size_t i) {
    auto at = [&](std::size_t k) { return i + k < s.size() ? static_cast<unsigned char>(s[i + k]) : 0u; };
    const unsigned a = at(0), b = at(1);
    if (a < 0x80) return 1;
    const std::size_t n = a >= 0xc2 && a < 0xe0 ? 2 : a >= 0xe0 && a < 0xf0 ? 3 : a >= 0xf0 && a < 0xf5 ? 4 : 0;
    for (std::size_t k = 1; k < n; ++k)
        if ((at(k) & 0xc0) != 0x80) return 0;
    // Longer than needed, half of a pair, or past the last character.
    if ((a == 0xe0 && b < 0xa0) || (a == 0xed && b >= 0xa0) || (a == 0xf0 && b < 0x90) || (a == 0xf4 && b >= 0x90)) return 0;
    return n;
}

std::string clean(std::string_view s) {
    std::string o;
    for (std::size_t i = 0; i < s.size();) {
        const auto c = static_cast<unsigned char>(s[i]);
        const std::size_t n = character(s, i);
        const bool code = c < 0x20 || c == 0x7f || (c == 0xc2 && n && static_cast<unsigned char>(s[i + 1]) < 0xa0);
        if (n && !code) o += s.substr(i, n);
        else o += '?';
        i += n ? n : 1;
    }
    return o;
}

} // namespace

std::string shown(std::string_view s) {
    // GitHub Actions would take a line that starts like this for a command.
    return (s.substr(0, 2) == "::" ? "./" : "") + clean(s);
}

namespace {

const UpstreamFile& upstream(const Copy& c, const FileMatch& m) { return c.library->files[m.file]; }
const Version& version(const Copy& c, const FileMatch& m) { return upstream(c, m).versions[m.version]; }

bool released(const Copy& c, const FileMatch& m) {
    const auto& runs = upstream(c, m).runs;
    return std::any_of(runs.begin(), runs.end(), [&](const ReleaseRun& r) { return r.version == m.version; });
}

// The newest of the copy's releases that has this version of the file.
std::optional<std::uint32_t> copy_release(const Copy& c, const FileMatch& m) {
    for (std::size_t i = c.releases.size(); i-- > 0;)
        if (c.library->version_at(upstream(c, m), c.releases[i]) == m.version) return c.releases[i];
    return std::nullopt;
}

} // namespace

// The best name for the upstream version of one file.
std::string copy_origin(const Copy& c, const FileMatch& m) {
    const Library& lib = *c.library;
    const Version& v = version(c, m);
    const auto& runs = upstream(c, m).runs;
    auto label = [&](std::uint32_t r) { return lib.releases[r].label; };
    if (auto r = copy_release(c, m)) return label(*r);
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
    if (c.known != State::same) return (c.known == State::older ? "older than " : "newer than ") + c.bound;
    if (!c.releases.empty()) {
        auto name = [&](std::uint32_t r) {
            const Release& x = lib.releases[r];
            return x.day ? x.label + " (" + format_day(x.day) + ")" : x.label;
        };
        if (c.releases.size() == 1) return name(c.releases[0]);
        return name(c.releases.front()) + " to " + name(c.releases.back());
    }
    if (c.snapshot) return (c.stated.empty() ? "" : c.stated + ", ") + "unreleased code of " + format_day(c.snapshot) +
                           (c.commit.empty() ? "" : " (commit " + c.commit + ")");
    // The library has no releases: name the version if all files agree on one.
    std::set<std::string> names;
    for (const FileMatch& m : c.files)
        if (m.state != State::part) names.insert(copy_origin(c, m));
    if (names.size() == 1) return *names.begin();
    return names.empty() ? "" : "several versions";
}

namespace {

// Release candidates and side branches are not what "latest" should point to.
bool plain(const Library& lib, const Release& r) {
    // The user's own releases are all meant, whatever their names look like: 2026-01-31.
    if (lib.own) return !is_candidate(r.label);
    for (const char* s : {"-", "rc", "beta", "alpha", "pre"})
        if (r.label.find(s) != std::string::npos) return false;
    return true;
}

// The highest number, but r131 is not newer than 1.12.0 when a project went from one to the other.
const Release* newest(const std::vector<const Release*>& all) {
    const Release* last = nullptr;
    for (const Release* r : all)
        if (!last || r->day >= last->day) last = r;
    auto dotted = [](const Release* r) { return r->label.find('.') != std::string::npos; };
    const Release* best = last;
    for (const Release* r : all)
        if (dotted(r) == dotted(last) && natural_less(best->label, r->label)) best = r;
    return best;
}

} // namespace

// The folder all files of a copy sit in.
std::string copy_folder(const Copy& c) {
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

namespace {

std::string link(const Copy& c, const FileMatch& m) {
    const Library& lib = *c.library;
    const Version& v = version(c, m);
    std::string ref, s = lib.browse;
    std::uint32_t where = v.path;
    std::optional<std::uint32_t> want = copy_release(c, m);
    for (const ReleaseRun& r : upstream(c, m).runs) {
        if (r.version != m.version || (want && (*want < r.first || *want - r.first >= r.count))) continue;
        ref = lib.releases[want ? *want : r.first + r.count - 1].tag;
        where = r.path;
    }
    if (ref.empty()) {
        ref = v.commit;
        if (!lib.browse_commit.empty()) s = lib.browse_commit;
    }
    const std::string& path = where ? lib.strings[where] : upstream(c, m).path;
    if (path.compare(0, 8, "https://") == 0) s = path;
    else if (ref.find("://") != std::string::npos) s = ref; // Git does not have this release
    for (auto [key, to] : {std::pair<std::string, std::string>{"{tag}", ref}, {"{path}", path}})
        if (std::size_t p = s.find(key); p != std::string::npos) s.replace(p, key.size(), to);
    if (s.compare(0, 4, "http") == 0)
        for (std::size_t p = 0; (p = s.find(' ', p)) != std::string::npos;) s.replace(p, 1, "%20");
    return s;
}

std::string json(std::string_view s) {
    std::string o = "\"";
    for (std::size_t i = 0; i < s.size();) {
        const char c = s[i];
        const std::size_t n = character(s, i);
        i += n ? n : 1;
        if (n == 0) {
            o += "\\ufffd";
        } else if (n > 1) {
            o += s.substr(i - n, n);
        } else if (c == '"' || c == '\\') {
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

} // namespace

std::string snippet(std::string_view line) {
    std::string s;
    for (char c : line) {
        if (s.empty() && (c == ' ' || c == '\t')) continue;
        if (static_cast<unsigned char>(c) >= 0x20 && c != 0x7f) s += c;
        else if (c == '\t') s += ' ';
        if (s.size() == 70) break;
    }
    if (s.size() < 70) return clean(s);
    // The last letter may be cut in two.
    while (!s.empty() && (static_cast<unsigned char>(s.back()) & 0xc0) == 0x80) s.pop_back();
    if (!s.empty() && static_cast<unsigned char>(s.back()) >= 0xc0) s.pop_back();
    return clean(s);
}

namespace {

// The start of these lines. A file of nothing but line ends must not fill the memory.
std::map<std::uint32_t, std::string> snippets(const std::filesystem::path& p, const std::vector<Edit>& edits, std::size_t most) {
    std::map<std::uint32_t, std::string> out;
    for (std::size_t i = 0; i < edits.size() && i < most; ++i)
        if (edits[i].added) out[edits[i].line];
    std::ifstream f(p, std::ios::binary);
    std::string line;
    std::uint32_t n = 0;
    char end = '\n';
    if (!out.empty() && std::getline(f, line) && f.eof() && old_mac(line)) end = '\r';
    f.clear();
    f.seekg(0);
    for (auto& [want, text] : out) {
        while (n < want && std::getline(f, line, end)) ++n;
        if (n < want) break;
        text = snippet(line);
    }
    return out;
}

bool outside(const FileMatch& m) { return m.state == State::older || m.state == State::newer; }

// "states version 1.30, older than any known (4.00)"
std::string why_outside(const FileMatch& m) {
    const char* side = m.state == State::older ? "older" : "newer";
    if (m.bound.empty()) return std::string("looks ") + side + " than any known version, like the files next to it";
    return "states version " + shown(m.stated) + ", " + side + " than any known (" + m.bound + ")";
}

const char* state_name(State s) {
    switch (s) {
    case State::same: return "same";
    case State::layout: return "comments";
    case State::changed: return "changed";
    case State::generated: return "generated";
    case State::older: return "older";
    case State::newer: return "newer";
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
            if (m.state == State::changed) ++(m.accepted ? t.accepted : t.changed);
            t.older += m.state == State::older;
            t.newer += m.state == State::newer;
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
        std::size_t whole = 0, same = 0, layout = 0, generated = 0, changed = 0, older = 0, newer = 0;
        for (const FileMatch& m : c.files) {
            whole += m.state != State::part;
            same += m.state == State::same;
            layout += m.state == State::layout;
            generated += m.state == State::generated;
            changed += m.state == State::changed;
            older += m.state == State::older;
            newer += m.state == State::newer;
        }
        if (whole) {
            o << shown(copy_folder(c)) << ": " << lib.name << " " << copy_version(c) << "\n";
            o << "  " << plural(whole, "file") << ": " << same << " as upstream";
            if (layout) o << ", " << layout << " with other comments";
            if (generated) o << ", " << generated << " made by the build";
            if (changed) o << ", " << changed << " changed";
            if (older) o << ", " << older << " too old to compare";
            if (newer) o << ", " << newer << " too new to compare";
            o << "\n";
            std::vector<const Release*> later;
            for (std::size_t r = 0; r < lib.releases.size(); ++r)
                if (plain(lib, lib.releases[r]) && (c.snapshot ? lib.releases[r].day > c.snapshot
                                               : (c.known == State::older && (c.edge == UINT32_MAX || r >= c.edge)) || (!c.releases.empty() && r > c.releases.back())))
                    later.push_back(&lib.releases[r]);
            if (const Release* latest = newest(later))
                o << "  " << plural(later.size(), "later release") << ", latest " << latest->label
                  << (latest->day ? " (" + format_day(latest->day) + ")" : "") << "\n";
        }
        for (const FileMatch& m : c.files) {
            if (m.state == State::part) {
                if (all)
                    o << shown(m.path) << ": holds " << lib.name << " code, closest to " << upstream(c, m).path << " "
                      << copy_origin(c, m) << "\n";
                continue;
            }
            if (outside(m)) {
                o << "  " << shown(m.path) << ": " << why_outside(m) << "\n";
                continue;
            }
            bool other = !c.releases.empty() && !copy_release(c, m);
            if (m.state != State::changed) {
                if (other) o << "  " << shown(m.path) << ": from " << copy_origin(c, m) << "\n";
                else if (all && m.state == State::generated)
                    o << "  " << shown(m.path) << ": made by the build, closest to " << upstream(c, m).path << "\n";
                else if (all) o << "  " << shown(m.path) << ": " << state_name(m.state) << "\n";
                continue;
            }
            if (m.accepted && !all) {
                o << "  " << shown(m.path) << ": changed, accepted\n";
                continue;
            }
            o << "  " << shown(m.path) << ": changed" << (m.accepted ? " and accepted" : "") << ", compared with "
              << copy_origin(c, m) << "\n";
            auto lines = snippets(root / m.path, m.edits, all ? m.edits.size() : kEdits);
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
                    if (const std::string& t = lines[e.line]; !t.empty()) o << "  " << t;
                } else {
                    o << plural(e.removed, "upstream statement") << " missing before this line";
                }
                o << "\n";
            }
            o << "    upstream: " << link(c, m) << "\n";
        }
    }
    for (const std::string& u : s.unread) o << "not checked: " << shown(u) << "\n";

    Totals t = count(s);
    o << plural(s.files, "C/C++ file") << " looked at, " << (t.copies ? plural(t.copies, "library copy", "library copies") : "no library copy")
      << " found";
    if (t.copies) o << ", " << plural(t.changed, "changed file");
    if (t.accepted) o << ", " << t.accepted << " more accepted";
    if (t.older) o << ", " << t.older << " too old to compare";
    if (t.newer) o << ", " << t.newer << " too new to compare";
    if (t.unread) o << ", " << t.unread << " not checked";
    const auto own = static_cast<std::size_t>(std::count_if(d.libraries.begin(), d.libraries.end(), [](const Library& l) { return l.own; }));
    const auto overlays = static_cast<std::size_t>(std::count_if(d.libraries.begin(), d.libraries.end(), [](const Library& l) { return l.overlay && !l.own; }));
    o << ".\nKnown: " << plural(d.libraries.size() - overlays - own, "library", "libraries");
    if (overlays) o << " and the edited copies in " << plural(overlays, "project");
    o << ", data from " << format_day(d.day);
    if (own) o << ", and " << plural(own, "library", "libraries") << " of your own";
    o << ".\n";
}

namespace {

// Text inside a workflow command, and inside one of its properties.
std::string command_text(std::string_view s, bool property) {
    std::string o;
    for (char c : s) {
        if (c == '%') o += "%25";
        else if (c == '\r') o += "%0D";
        else if (c == '\n') o += "%0A";
        else if (property && c == ':') o += "%3A";
        else if (property && c == ',') o += "%2C";
        else o += c;
    }
    return o;
}

// Code in a Markdown table cell, safe for any file name.
std::string cell(std::string_view s) {
    std::string o = "<code>";
    for (char c : s) {
        if (c == '&') o += "&amp;";
        else if (c == '<') o += "&lt;";
        else if (c == '>') o += "&gt;";
        else if (static_cast<unsigned char>(c) < 0x20) o += ' ';
        else if (std::string_view("|`*_[]\\@#~:").find(c) != std::string_view::npos)
            o += "&#" + std::to_string(static_cast<int>(c)) + ";";
        else o += c;
    }
    return o + "</code>";
}

} // namespace

void print_github(std::ostream& o, std::ostream& summary, const Data& d, const Scan& s,
                  const std::filesystem::path& root, const std::string& prefix) {
    // The report quotes the project's code, which must not be read as commands.
    std::random_device rd;
    std::string token = "rscopied-" + std::to_string(rd()) + "-" + std::to_string(rd());
    o << "::stop-commands::" << token << "\n";
    print_text(o, d, s, root, false);
    o << "::" << token << "::\n";

    std::string rows;
    for (const Copy& c : s.copies)
        for (const FileMatch& m : c.files) {
            if (outside(m))
                o << "::warning file=" << command_text(prefix + m.path, true) << ",title=rsCopied::"
                  << command_text(c.library->name + ": " + why_outside(m) + ". Not compared.", false) << "\n";
            if (m.state != State::changed || m.accepted || m.edits.empty()) continue;
            const Edit& e = m.edits.front();
            std::string what = "Differs from " + c.library->name + " " + copy_origin(c, m) + " in " +
                               plural(m.edits.size(), "place") + ".";
            o << "::error file=" << command_text(prefix + m.path, true) << ",line=" << e.line
              << ",title=rsCopied::" << command_text(what, false) << "\n";
            rows += "| " + cell(m.path) + " | " + cell(c.library->name + " " + copy_origin(c, m)) + " | " +
                    std::to_string(m.edits.size()) + " |\n";
        }
    for (const std::string& u : s.unread) o << "::warning title=rsCopied::Not checked: " << command_text(u, false) << "\n";

    Totals t = count(s);
    summary << "### rsCopied\n\n";
    if (!t.copies) summary << "No library copy found in " << plural(s.files, "C/C++ file") << ".\n";
    else {
        summary << "| Folder | Library | Files | Changed | Accepted |\n|---|---|---:|---:|---:|\n";
        for (const Copy& c : s.copies) {
            std::size_t whole = 0, changed = 0, accepted = 0;
            for (const FileMatch& m : c.files) {
                whole += m.state != State::part;
                if (m.state == State::changed) ++(m.accepted ? accepted : changed);
            }
            if (whole)
                summary << "| " << cell(copy_folder(c)) << " | " << cell(c.library->name + " " + copy_version(c)) << " | " << whole
                        << " | " << changed << " | " << accepted << " |\n";
        }
    }
    if (!rows.empty()) summary << "\n| Changed file | Compared with | Places |\n|---|---|---:|\n" << rows;
    if (t.older + t.newer)
        summary << "\n" << plural(t.older + t.newer, "file") << " too old or too new to compare, see the log.\n";
    if (t.unread) summary << "\n" << plural(t.unread, "file") << " could not be checked, see the log.\n";
    summary << "\nLibrary data from " << format_day(d.day) << ".\n";
}

void print_libraries(std::ostream& o, const Data& d) {
    for (const Library& lib : d.libraries) {
        o << lib.name;
        std::vector<const Release*> all;
        for (const Release& r : lib.releases)
            if (plain(lib, r)) all.push_back(&r);
        if (all.empty() && lib.own && !lib.releases.empty()) all.push_back(&lib.releases.back());
        if (const Release* latest = newest(all)) o << ", up to " << latest->label;
        else {
            std::int32_t day = 0;
            for (const UpstreamFile& f : lib.files)
                for (const Version& v : f.versions) day = std::max(day, v.day);
            o << ", up to " << format_day(day);
        }
        if (!lib.home.empty()) o << "  " << lib.home;
        o << "\n";
    }
}

void print_json(std::ostream& o, const Data& d, const Scan& s) {
    o << "{\"data\":" << json(format_day(d.day)) << ",\"files\":" << s.files << ",\"copies\":[";
    bool first = true;
    for (const Copy& c : s.copies) {
        const Library& lib = *c.library;
        o << (first ? "" : ",") << "\n{\"library\":" << json(lib.name) << ",\"folder\":" << json(copy_folder(c)) << ",\"releases\":[";
        first = false;
        for (std::size_t i = 0; i < c.releases.size(); ++i)
            o << (i ? "," : "") << json(lib.releases[c.releases[i]].label);
        o << "],\"version\":" << json(copy_version(c)) << ",\"files\":[";
        for (std::size_t i = 0; i < c.files.size(); ++i) {
            const FileMatch& m = c.files[i];
            o << (i ? "," : "") << "\n {\"path\":" << json(m.path) << ",\"state\":\"" << state_name(m.state)
              << "\",\"accepted\":" << (m.accepted ? "true" : "false") << ",\"upstream_path\":" << json(upstream(c, m).path) << ",\"upstream_version\":" << json(copy_origin(c, m))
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

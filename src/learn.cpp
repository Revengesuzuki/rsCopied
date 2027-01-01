// SPDX-License-Identifier: GPL-3.0-or-later
#include "learn.hpp"

#include <algorithm>
#include <chrono>
#include <fstream>
#include <map>
#include <set>
#include <stdexcept>
#include <unordered_map>

#include "folders.hpp"
#include "report.hpp"
#include "units.hpp"

namespace fs = std::filesystem;

namespace rsc {
namespace {

constexpr std::size_t kBiggest = 16u << 20;  // upstream's biggest file has 10 MB
constexpr std::size_t kStart = 1u << 16;     // a version is stated near the start of a file

bool digit(char c) { return c >= '0' && c <= '9'; }

struct Unpacked {
    std::string tag, label;                  // the name of the folder and the version in it
    std::map<std::string, std::string> text; // by path
};

// "libfoo-1.2.3" is release 1.2.3.
std::string label_in(const std::string& folder) {
    for (std::size_t i = 0; i < folder.size(); ++i) {
        if (!digit(folder[i])) continue;
        // The 2 in "lua2-5.1" is part of the name if there is another number behind it.
        const std::size_t cut = folder.find_first_of("-_ ", i);
        if (cut != std::string::npos && folder.find('.', i) > cut && folder.find_first_of("0123456789", cut) != std::string::npos &&
            i > 0 && folder[i - 1] != '-' && folder[i - 1] != '_' && folder[i - 1] != ' ' && folder[i - 1] != 'v') {
            i = cut;
            continue;
        }
        return folder.substr(i);
    }
    return folder;
}

struct Macro {
    std::string name, value;
};

std::vector<Macro> macros_of(std::string_view text) {
    std::vector<Macro> out;
    text = text.substr(0, kStart);
    for (std::size_t p = 0; (p = text.find("define", p)) != std::string_view::npos; p += 6) {
        std::size_t a = text.find_first_not_of(" \t", p + 6);
        if (a == std::string_view::npos || a == p + 6) continue;
        std::size_t e = a;
        while (e < text.size() && (digit(text[e]) || text[e] == '_' || (text[e] >= 'a' && text[e] <= 'z') || (text[e] >= 'A' && text[e] <= 'Z'))) ++e;
        std::string name(text.substr(a, e - a));
        if (name.empty()) continue;
        std::string value = stated_version({"*", "", {name}}, "", text);
        if (!value.empty() && value.size() < 40) out.push_back({std::move(name), std::move(value)});
    }
    return out;
}

// 1.3.0 is the same version as 1.3.
std::string short_version(std::string s) {
    while (s.size() > 2 && s.compare(s.size() - 2, 2, ".0") == 0) s.resize(s.size() - 2);
    return s;
}

// A folder may be called kit_1_3_0.
bool same_version(const std::string& stated, std::string label) {
    for (std::size_t i = 1; i + 1 < label.size(); ++i)
        if (label[i] == '_' && digit(label[i - 1]) && digit(label[i + 1])) label[i] = '.';
    return short_version(stated) == short_version(label);
}

// 1.3-rc1 comes before 1.3.
bool comes_before(const Unpacked& a, const Unpacked& b) {
    std::string x, y;
    const bool early_a = is_candidate(a.label, &x), early_b = is_candidate(b.label, &y);
    x = short_version(x), y = short_version(y);
    if (x != y) return natural_less(x, y);
    if (early_a != early_b) return early_a;
    return natural_less(a.label, b.label);
}

// A macro that says which version a release is. It has to be right in three of four
// releases, because now and then somebody forgets to raise it.
std::vector<VersionRule> stated_in(const std::vector<Unpacked>& all) {
    std::vector<VersionRule> tries;
    const Unpacked& last = all.back();
    for (const auto& [path, text] : last.text) {
        const std::vector<Macro> macros = macros_of(text);
        for (const Macro& m : macros) {
            if (same_version(m.value, last.label)) tries.push_back({base_name(path), "", {m.name}});
            // FOO_VERSION_MAJOR, FOO_VERSION_MINOR and so on.
            const std::size_t at = m.name.find("MAJOR");
            if (at == std::string::npos) continue;
            for (const char* third : {"PATCH", "PATCHLEVEL", "MICRO", "REVISION", "RELEASE", "BUILD", ""}) {
                VersionRule r{base_name(path), "", {m.name}};
                for (const std::string& part : {std::string("MINOR"), std::string(third)})
                    if (!part.empty()) r.macros.push_back(std::string(m.name).replace(at, 5, part));
                if (same_version(stated_version(r, r.file, text), last.label)) tries.push_back(r);
            }
        }
    }
    auto version = [](const VersionRule& r) { return r.macros[0].find("VER") != std::string::npos || r.macros[0].find("ver") != std::string::npos; };
    std::stable_sort(tries.begin(), tries.end(), [&](const VersionRule& a, const VersionRule& b) { return version(a) > version(b); });
    for (const VersionRule& r : tries) {
        const auto right = std::count_if(all.begin(), all.end(), [&](const Unpacked& u) {
            bool said = false;
            for (const auto& [path, text] : u.text) {
                if (base_name(path) != r.file) continue;
                if (!same_version(stated_version(r, r.file, text), u.label)) return false;
                said = true;
            }
            return said;
        });
        if (static_cast<std::size_t>(right) * 4 >= all.size() * 3) return {r};
    }
    return {};
}

// The name a file has in the last release that has it, for every release. If a path is
// gone in the next release and one file of that name is new there, it has moved.
std::vector<std::map<std::string, std::string>> names_over_time(const std::vector<Unpacked>& all) {
    std::vector<std::map<std::string, std::string>> out(all.size());
    std::set<std::string> taken;
    for (std::size_t r = all.size(); r-- > 0;) {
        std::map<std::string, std::vector<std::string>> fresh;
        if (r + 1 < all.size())
            for (const auto& [path, name] : out[r + 1])
                if (!all[r].text.count(path)) fresh[base_name(path)].push_back(name);
        std::map<std::string, std::size_t> gone;
        for (const auto& [path, text] : all[r].text)
            if (r + 1 < all.size() && !out[r + 1].count(path)) ++gone[base_name(path)];
        for (const auto& [path, text] : all[r].text) {
            std::string name = path;
            if (r + 1 < all.size()) {
                if (auto same = out[r + 1].find(path); same != out[r + 1].end()) name = same->second;
                else if (auto f = fresh.find(base_name(path)); f != fresh.end() && f->second.size() == 1 && gone[base_name(path)] == 1) name = f->second[0];
                else while (taken.count(name)) name += " (before)";
            }
            taken.insert(name);
            out[r][path] = name;
        }
    }
    return out;
}

class Builder {
public:
    explicit Builder(Library& lib) : lib_(lib) { string_id(""); }

    void add(const std::string& name, const std::string& path, std::uint32_t release, std::string_view text) {
        Source s = split_units(text);
        if (s.units.empty()) return;
        auto [at, fresh] = files_.try_emplace(name, static_cast<std::uint32_t>(lib_.files.size()));
        if (fresh) lib_.files.emplace_back().path = name, last_.emplace_back(), codes_.emplace_back();
        UpstreamFile& f = lib_.files[at->second];
        auto [v, changed] = codes_[at->second].try_emplace(s.code, static_cast<std::uint32_t>(f.versions.size()));
        if (changed) {
            std::vector<std::uint32_t> ids;
            for (const Unit& u : s.units) {
                auto [id, is_new] = units_.try_emplace(u.hash, static_cast<std::uint32_t>(lib_.units.size()));
                if (is_new) lib_.units.push_back(u.hash);
                ids.push_back(id->second);
            }
            Version n;
            n.base = static_cast<std::int32_t>(f.versions.size()) - 1;
            n.size = static_cast<std::uint32_t>(ids.size());
            n.code = s.code;
            n.stated = string_id(stated_version(lib_.rules, base_name(path), text));
            n.path = string_id(path == name ? "" : path);
            n.edits = lib_.bytes.size();
            // Always from the version before, which is the last one added.
            std::vector<std::uint32_t>& before = last_[at->second];
            const std::vector<std::uint64_t> x(before.begin(), before.end()), y(ids.begin(), ids.end());
            lib_.bytes += encode_edits(diff(x, y), ids);
            before = std::move(ids);
            f.versions.push_back(std::move(n));
        }
        auto& texts = f.versions[v->second].texts;
        const auto t = static_cast<std::uint32_t>(s.text);
        if (std::find(texts.begin(), texts.end(), t) == texts.end()) texts.push_back(t);
        const std::uint32_t where = string_id(path == name ? "" : path);
        if (!f.runs.empty() && f.runs.back().version == v->second && f.runs.back().path == where && f.runs.back().first + f.runs.back().count == release)
            ++f.runs.back().count;
        else
            f.runs.push_back({release, 1, v->second, where});
    }

private:
    std::uint32_t string_id(const std::string& s) {
        auto [it, fresh] = strings_.try_emplace(s, static_cast<std::uint32_t>(lib_.strings.size()));
        if (fresh) lib_.strings.push_back(s);
        return it->second;
    }

    Library& lib_;
    std::map<std::string, std::uint32_t> files_;
    std::vector<std::vector<std::uint32_t>> last_;
    std::vector<std::unordered_map<std::uint64_t, std::uint32_t>> codes_;
    std::unordered_map<std::uint64_t, std::uint32_t> units_;
    std::unordered_map<std::string, std::uint32_t> strings_;
};

void write_new(const fs::path& out, const std::string& bytes) {
    std::error_code ec;
    fs::path part = out;
    part += ".part";
    for (const fs::path& p : {out, part})
        if (fs::symlink_status(p, ec).type() != fs::file_type::not_found) fail(p.string() + " is there already");
    std::ofstream f(part, std::ios::binary);
    if (!f) fail("cannot write " + part.string());
    f << bytes;
    f.close();
    if (f) fs::rename(part, out, ec);
    if (f && !ec) return;
    fs::remove(part, ec);
    fail("cannot write " + out.string());
}

} // namespace

void learn(std::ostream& o, const Data& known, const Matcher& matcher, const Learn& what) {
    if (what.name.empty() || shown(what.name) != what.name) fail("this is no name for a library");
    for (const Library& l : known.libraries)
        if (l.name == what.name) fail("there is a library called " + l.name + " already");
    std::vector<fs::path> read_only;
    for (const fs::path& given : what.releases) unpacked(given), read_only.push_back(fs::canonical(given));
    const fs::path out = place_for(what.out, read_only);
    std::error_code ec;
    if (fs::symlink_status(out, ec).type() != fs::file_type::not_found) fail(what.out.string() + " is there already");

    std::vector<Unpacked> all;
    std::map<std::string, std::size_t> others;   // files of known libraries
    std::vector<std::string> skipped;
    bool fork = false;
    for (const fs::path& given : what.releases) {
        const fs::path at = unpacked(given);
        Unpacked u;
        u.tag = fs::canonical(given).filename().string();
        u.label = label_in(u.tag);
        // The outer folder may be called "new", the one in the archive has the version.
        if (std::none_of(u.tag.begin(), u.tag.end(), digit)) u.tag = at.filename().string(), u.label = label_in(u.tag);
        if (shown(u.tag) != u.tag) fail(given.string() + " has a name that cannot be used for a release");
        for (const Unpacked& before : all)
            if (before.label == u.label) fail("two folders are release " + u.label + ". The version is taken from the name of the folder");
        const Scan s = matcher.scan(at);
        if (!s.unread.empty()) fail("cannot read all of " + given.string() + ": " + s.unread.front());
        std::set<std::string> theirs;
        for (const Copy& c : s.copies)
            for (const FileMatch& m : c.files) {
                if (m.state == State::changed) fork = true;
                if (m.state != State::same && m.state != State::layout && m.state != State::generated) continue;
                theirs.insert(m.path);
                ++others[c.library->name];
            }
        for (const auto& [path, file] : files_in(at)) {
            if (!is_code(file) || theirs.count(path)) continue;
            std::optional<std::string> text = read_file(file);
            if (!text) fail("cannot read " + file.string());
            if (shown(path) != path) skipped.push_back(u.tag + "/" + path);
            else if (text->size() > kBiggest || text->find('\0') != std::string::npos) skipped.push_back(u.tag + "/" + path);
            else u.text[path] = std::move(*text);
        }
        if (u.text.empty()) fail("no C or C++ files of its own in " + given.string());
        all.push_back(std::move(u));
    }
    std::stable_sort(all.begin(), all.end(), comes_before);

    Data d;
    d.day = static_cast<std::int32_t>(std::chrono::floor<std::chrono::days>(std::chrono::system_clock::now()).time_since_epoch().count());
    Library& lib = d.libraries.emplace_back();
    lib.name = what.name;
    lib.browse = "{tag}/{path}";
    lib.fork = fork;
    lib.rules = stated_in(all);
    const auto names = names_over_time(all);
    Builder b(lib);
    for (std::uint32_t r = 0; r < all.size(); ++r) {
        lib.releases.push_back({all[r].tag, all[r].label, 0});
        for (const auto& [path, text] : all[r].text) b.add(names[r].at(path), path, r, text);
    }
    if (lib.files.empty()) fail("there is no code in these files");
    std::string bytes = write_data(d);
    read_data(bytes);  // never leave a file that cannot be read back
    write_new(out, bytes);

    std::size_t versions = 0;
    for (const UpstreamFile& f : lib.files) versions += f.versions.size();
    o << lib.name << ": " << plural(all.size(), "release") << ", " << all.front().label;
    if (all.size() > 1) o << " to " << all.back().label;
    o << "\n  " << plural(lib.files.size(), "file") << " in " << plural(versions, "version") << "\n";
    if (!lib.rules.empty()) {
        o << "  states its version in " << shown(lib.rules[0].file) << ":";
        for (const std::string& m : lib.rules[0].macros) o << " " << m;
        o << "\n";
    } else {
        o << "  no macro with the version found, so copies older or newer than these releases are called changed\n";
    }
    for (const auto& [name, n] : others) o << "  left out: " << plural(n, "file") << " of " << name << "\n";
    for (const std::string& s : skipped) o << "  left out: " << shown(s) << ", too big, no text or with an odd name\n";
    std::string file = shown(what.out.string());
    if (file.find(' ') != std::string::npos) file = "\"" + file + "\"";
    o << file << " written, " << bytes.size() / 1024 + 1 << " KB. Use it with --also " << file << ".\n";
}

void add_own(Data& to, Data own, const std::string& from) {
    for (Library& l : own.libraries) {
        // Such a file may come with a project from anybody. Its names get printed.
        bool clean = !l.name.empty();
        auto look = [&](const std::string& s) { clean = clean && shown(s) == s; };
        for (const std::string* s : {&l.name, &l.home, &l.browse, &l.browse_commit}) look(*s);
        for (const Release& r : l.releases) look(r.tag), look(r.label);
        for (const std::string& s : l.strings) look(s);
        for (const UpstreamFile& f : l.files) {
            look(f.path);
            for (const Version& v : f.versions) look(v.commit);
        }
        if (!clean) fail(from + " has names in it that cannot be shown");
        for (const Library& k : to.libraries)
            if (k.name == l.name) fail(from + " has a library called " + shown(l.name) + ", and there is one already");
        l.own = true;
        to.libraries.push_back(std::move(l));
    }
}

} // namespace rsc

// SPDX-License-Identifier: GPL-3.0-or-later
#include "carry.hpp"

#include <algorithm>
#include <fstream>
#include <iterator>
#include <map>
#include <optional>
#include <set>
#include <stdexcept>
#include <tuple>
#include <unordered_map>
#include <unordered_set>

#include "merge.hpp"
#include "report.hpp"
#include "units.hpp"

namespace fs = std::filesystem;

namespace rsc {
namespace {

constexpr std::uintmax_t kBiggest = 128u << 20;
constexpr std::size_t kMerged = 16u << 20;  // upstream's biggest file has 10 MB
constexpr std::size_t kList = 6;        // names of one kind that are printed without --all
constexpr double kAlike = 0.5;          // share of lines two files of the same name have in common if one is from the other

using Files = std::map<std::string, fs::path>;  // by the path inside the folder

std::string folder_of(const std::string& path) { return path.substr(0, path.rfind('/') + 1); }
std::string base_name(const std::string& path) { return path.substr(path.rfind('/') + 1); }

[[noreturn]] void fail(const std::string& why) { throw std::runtime_error(why); }

std::string plural(std::size_t n, const std::string& one) { return std::to_string(n) + " " + one + (n == 1 ? "" : "s"); }

// Regular files only. Links may lead anywhere.
Files files_in(const fs::path& root) {
    Files out;
    std::error_code ec;
    fs::recursive_directory_iterator it(root, fs::directory_options::skip_permission_denied, ec), end;
    if (ec) fail("cannot open " + root.string() + ": " + ec.message());
    while (it != end) {
        std::error_code err;
        const fs::file_status st = it->symlink_status(err);
        if (!err && fs::is_directory(st) && it->path().filename() == ".git") it.disable_recursion_pending();
        if (!err && fs::is_regular_file(st)) {
            try {
                out[it->path().lexically_relative(root).generic_string()] = it->path();
            } catch (const std::exception&) {
                // Windows allows names that are no text. No release has one.
            }
        }
        it.increment(ec);
        if (ec) fail("cannot list " + root.string() + ": " + ec.message());
    }
    return out;
}

std::optional<std::string> read_file(const fs::path& p) {
    std::error_code ec;
    if (fs::file_size(p, ec) > kBiggest || ec) return std::nullopt;
    std::ifstream f(p, std::ios::binary);
    std::string text(std::istreambuf_iterator<char>(f), {});
    if (!f && !f.eof()) return std::nullopt;
    return text;
}

// An archive often has one folder with everything in it.
fs::path unpacked(const fs::path& root) {
    std::error_code ec;
    fs::path at = fs::canonical(root, ec);
    if (ec || !fs::is_directory(at, ec)) fail(root.string() + " is not a folder");
    for (int depth = 0; depth < 8; ++depth) {
        fs::directory_iterator it(at, ec), end;
        if (ec) fail("cannot open " + at.string() + ": " + ec.message());
        if (it == end || !fs::is_directory(it->symlink_status(ec))) break;
        const fs::path only = it->path();
        it.increment(ec);
        if (ec || it != end) break;
        at = only;
    }
    return at;
}

std::size_t whole_files(const Copy& c) {
    return static_cast<std::size_t>(std::count_if(c.files.begin(), c.files.end(), [](const FileMatch& m) { return m.state != State::part; }));
}

const Copy* biggest(const Scan& s, const Library* of) {
    const Copy* best = nullptr;
    for (const Copy& c : s.copies)
        if (c.library == of && whole_files(c) && (!best || whole_files(c) > whole_files(*best))) best = &c;
    return best;
}

// The copy in a release that tells which library it is. A release can have parts of
// others in it, and the project should have the same one.
const Copy* main_copy(const Scan& release, const Scan& project) {
    const Copy* best = nullptr;
    std::tuple<bool, bool, std::size_t> top{};
    for (const Copy& c : release.copies) {
        const std::tuple<bool, bool, std::size_t> rank{biggest(project, c.library) != nullptr, !c.library->overlay, whole_files(c)};
        if (whole_files(c) && (!best || rank > top)) best = &c, top = rank;
    }
    return best;
}

// The project's copy of a library. Its files can be in several folders, headers in one
// and code in another. That is still one copy as long as no file is there twice.
// Returns the folders of other copies, which are left alone.
std::vector<std::string> choose_copy(const Scan& project, const Library& lib, const fs::path& at, Copy& out) {
    std::vector<const Copy*> all;
    for (const Copy& c : project.copies)
        if (c.library == &lib && whole_files(c)) all.push_back(&c);
    if (all.empty()) fail("no copy of " + lib.name + " found in " + at.string());
    std::stable_sort(all.begin(), all.end(), [](const Copy* a, const Copy* b) { return whole_files(*a) > whole_files(*b); });
    std::set<std::uint32_t> seen;
    bool twice = false;
    for (const Copy* c : all) {
        std::set<std::uint32_t> here;
        for (const FileMatch& m : c->files)
            if (m.state != State::part) here.insert(m.file);
        for (std::uint32_t f : here) twice |= !seen.insert(f).second;
    }
    std::vector<std::string> others;
    if (twice) {
        // The one in the folder itself is meant if there is one.
        const auto top = std::find_if(all.begin(), all.end(), [](const Copy* c) { return copy_folder(*c) == "."; });
        std::string places;
        for (const Copy* c : all) {
            places += (places.empty() ? "" : ", ") + copy_folder(*c);
            if (top != all.end() && c != *top) others.push_back(copy_folder(*c));
        }
        if (top == all.end()) fail("more than one copy of " + lib.name + ", so give the folder of one: " + places);
        const Copy* chosen = *top;
        all.assign(1, chosen);
    }
    out = *all.front();
    for (std::size_t i = 1; i < all.size(); ++i) {
        out.files.insert(out.files.end(), all[i]->files.begin(), all[i]->files.end());
        std::vector<std::uint32_t> both;
        std::set_intersection(out.releases.begin(), out.releases.end(), all[i]->releases.begin(), all[i]->releases.end(), std::back_inserter(both));
        if (!both.empty()) out.releases = both;
    }
    std::sort(out.files.begin(), out.files.end(), [](const FileMatch& a, const FileMatch& b) { return a.path < b.path; });
    return others;
}

Scan read_release(const Matcher& matcher, const fs::path& at) {
    Scan s = matcher.scan(at);
    if (!s.unread.empty()) fail("cannot read all of " + at.string() + ": " + s.unread.front());
    return s;
}

// The files of a library in a release, wherever in it they are.
std::vector<const FileMatch*> matches(const Scan& s, const Library& lib) {
    std::vector<const FileMatch*> out;
    for (const Copy& c : s.copies)
        if (c.library == &lib)
            for (const FileMatch& m : c.files)
                if (m.state != State::part) out.push_back(&m);
    return out;
}

// The releases that have the most of these files. One release can look like several
// copies if upstream keeps its files in several places.
std::vector<std::uint32_t> releases_of(const Copy& biggest, const std::vector<const FileMatch*>& files) {
    std::vector<std::uint32_t> out;
    if (biggest.releases.empty()) return out;
    const Library& lib = *biggest.library;
    std::size_t top = 1;
    for (std::uint32_t r = 0; r < lib.releases.size(); ++r) {
        const auto n = static_cast<std::size_t>(std::count_if(files.begin(), files.end(), [&](const FileMatch* m) {
            return lib.version_at(lib.files[m->file], r) == m->version;
        }));
        if (n > top) out.clear(), top = n;
        if (n == top) out.push_back(r);
    }
    return out;
}

// A short name for the release in a folder.
std::string label_of(const Copy& c, const std::vector<std::uint32_t>& releases, const fs::path& at) {
    if (!releases.empty()) return c.library->releases[releases.back()].label;
    for (const FileMatch& m : c.files)
        if (m.state == State::newer && !m.stated.empty()) return shown(m.stated);
    if (c.snapshot) return "the code of " + format_day(c.snapshot);
    return shown(at.filename().string());
}

// Of files that are the same one upstream, the one whose folders fit best.
std::string pick(const std::vector<std::string>& from, const std::string& path) {
    auto ending = [&](const std::string& s) {
        std::size_t n = 0;
        while (n < s.size() && n < path.size() && s[s.size() - 1 - n] == path[path.size() - 1 - n]) ++n;
        return n;
    };
    std::string best;
    for (const std::string& s : from)
        if (best.empty() || ending(s) > ending(best) || (ending(s) == ending(best) && s.size() < best.size())) best = s;
    return best;
}

std::unordered_set<std::uint64_t> statements(std::string_view text) {
    std::unordered_set<std::uint64_t> out;
    for (const Unit& u : split_units(text).units) out.insert(u.hash);
    return out;
}

// The version of a file that has the most statements in common with the text.
std::uint32_t closest(const Library& lib, std::uint32_t file, std::string_view text) {
    std::unordered_map<std::uint64_t, std::uint32_t> have;
    for (const Unit& u : split_units(text).units) ++have[u.hash];
    std::uint32_t best = 0;
    std::optional<double> top;
    lib.each_version(lib.files[file], [&](std::uint32_t v, const std::vector<std::uint32_t>& seq) {
        std::unordered_map<std::uint64_t, std::uint32_t> left = have;
        std::size_t shared = 0;
        for (std::uint32_t u : seq)
            if (auto k = left.find(lib.units[u]); k != left.end() && k->second) --k->second, ++shared;
        // What is missing counts, what the project has added does not.
        if (const double share = double(shared) * 2 - double(seq.size()); !top || share > *top) top = share, best = v;
    });
    return best;
}

// Whether a statement tells the project's file from the old release only because the
// version it was made from is another one, and the new release goes with the old one.
bool differs_by_upstream(const Library& lib, const FileMatch& m, std::string_view my_text, std::string_view old_text, std::string_view new_text) {
    const auto mine = statements(my_text), old = statements(old_text), fresh = statements(new_text);
    std::unordered_set<std::uint64_t> origin;
    for (std::uint32_t u : lib.version_units(lib.files[m.file], m.version)) origin.insert(lib.units[u]);
    return std::any_of(old.begin(), old.end(), [&](std::uint64_t u) { return !mine.count(u) && !origin.count(u) && fresh.count(u); }) ||
           std::any_of(mine.begin(), mine.end(), [&](std::uint64_t u) { return origin.count(u) && !old.count(u) && !fresh.count(u); });
}

// Share of the longer one's lines that both have.
double alike(std::string_view a, std::string_view b) {
    auto lines = [](std::string_view s) {
        std::vector<std::uint64_t> out;
        while (!s.empty()) {
            std::size_t p = std::min(s.find('\n'), s.size() - 1);
            std::string_view l = s.substr(0, p + 1);
            while (!l.empty() && (l.back() == '\n' || l.back() == '\r' || l.back() == ' ' || l.back() == '\t')) l.remove_suffix(1);
            if (!l.empty()) out.push_back(hash_bytes(l));
            s.remove_prefix(p + 1);
        }
        std::sort(out.begin(), out.end());
        return out;
    };
    const std::vector<std::uint64_t> x = lines(a), y = lines(b);
    std::vector<std::uint64_t> both;
    std::set_intersection(x.begin(), x.end(), y.begin(), y.end(), std::back_inserter(both));
    return x.empty() && y.empty() ? 1 : double(both.size()) / double(std::max(x.size(), y.size()));
}

// How the lines begin that the project has in each place.
std::vector<std::string> line_starts(std::string_view text, const std::vector<MergePart>& parts) {
    std::vector<std::string> out;
    std::uint32_t line = 1;
    std::size_t at = 0;
    for (const MergePart& p : parts) {
        while (line < p.mine && at != std::string_view::npos) {
            at = text.find('\n', at);
            if (at != std::string_view::npos) ++at;
            ++line;
        }
        out.push_back(at == std::string_view::npos ? "" : snippet(text.substr(at, std::min(text.find('\n', at), text.size()) - at)));
    }
    return out;
}

bool is_text(std::string_view s) { return s.find('\0') == std::string_view::npos; }

// The folder for the result. It gets its name when all is written, so half a result
// is never taken for a whole one.
class Output {
public:
    explicit Output(const fs::path& out) : out_(out), part_(out) {
        part_ += ".part";
        std::error_code ec;
        for (const fs::path& p : {out_, part_})
            if (const fs::file_status st = fs::symlink_status(p, ec); st.type() != fs::file_type::not_found)
                fail(p.string() + " is there already");
        if (!fs::create_directory(part_, ec) || ec) fail("cannot make " + part_.string() + (ec ? ": " + ec.message() : ""));
        made_.push_back(part_);
    }
    Output(const Output&) = delete;
    Output& operator=(const Output&) = delete;
    ~Output() {
        std::error_code ec;
        while (!made_.empty()) {
            fs::remove(made_.back(), ec);
            made_.pop_back();
        }
    }

    void write(const std::string& path, std::string_view text, const fs::path& like) {
        fs::path at = part_;
        const fs::path inside(path);
        for (auto i = inside.begin(); std::next(i) != inside.end(); ++i) {
            at /= *i;
            std::error_code ec;
            if (fs::create_directory(at, ec)) made_.push_back(at);
            else if (ec) fail("cannot make " + at.string() + ": " + ec.message());
        }
        at /= inside.filename();
        made_.push_back(at);
        std::ofstream f(at, std::ios::binary);
        f.write(text.data(), static_cast<std::streamsize>(text.size()));
        f.close();
        if (!f) fail("cannot write " + at.string());
        // A script stays one.
        std::error_code ec;
        const auto run = fs::perms::owner_exec | fs::perms::group_exec | fs::perms::others_exec;
        if (const fs::perms p = fs::status(like, ec).permissions() & run; !ec && p != fs::perms::none)
            fs::permissions(at, p, fs::perm_options::add, ec);
    }

    void finish() {
        std::error_code ec;
        if (fs::exists(fs::symlink_status(out_, ec))) fail(out_.string() + " is there already");
        fs::rename(part_, out_, ec);
        if (ec) fail("cannot make " + out_.string() + ": " + ec.message());
        made_.clear();
    }

private:
    fs::path out_, part_;
    std::vector<fs::path> made_;
};

// Where out really is. It may not be in one of the folders that are only read.
fs::path place_for(const fs::path& out, std::initializer_list<fs::path> read_only) {
    fs::path name = out;
    if (!name.has_filename()) name = name.parent_path();
    std::error_code ec;
    const fs::path parent = fs::canonical(name.has_parent_path() ? name.parent_path() : fs::path("."), ec);
    if (ec || !fs::is_directory(parent, ec)) fail("the folder for " + out.string() + " is not there");
    if (name.filename().empty() || name.filename() == "." || name.filename() == "..") fail(out.string() + " is no name for a new folder");
    for (fs::path up = parent;; up = up.parent_path()) {
        for (const fs::path& r : read_only)
            if (fs::equivalent(up, r, ec)) fail(out.string() + " is inside " + r.string() + ", where nothing is written");
        if (up == up.parent_path()) break;
    }
    return parent / name.filename();
}

struct Rows {
    std::string title;
    std::vector<std::string> names;

    void print(std::ostream& o, bool all) const {
        for (std::size_t i = 0; i < names.size(); ++i) {
            if (!all && i == kList) {
                o << "  and " << plural(names.size() - i, "more file") << ": " << title << "\n";
                break;
            }
            o << "  " << shown(names[i]) << ": " << title << "\n";
        }
    }
};

} // namespace

int carry_over(std::ostream& o, const Matcher& matcher, const Carry& what) {
    std::error_code ec;
    const fs::path project = fs::canonical(what.project, ec);
    if (ec || !fs::is_directory(project, ec)) fail(what.project.string() + " is not a folder");
    const fs::path from = unpacked(what.from), to = unpacked(what.to);
    const fs::path out = place_for(what.out, {project, fs::canonical(what.from), fs::canonical(what.to)});

    // The old folder has to be a release, or its differences would look like the project's.
    const Scan mine = matcher.scan(project), olds = read_release(matcher, from);
    const Copy* old = main_copy(olds, mine);
    if (!old) fail("no library found in " + what.from.string());
    const Library& lib = *old->library;
    for (const FileMatch* m : matches(olds, lib)) {
        if (m->state == State::changed) fail(what.from.string() + " is not a release of " + lib.name + ": " + m->path + " was changed");
        if (m->state == State::older || m->state == State::newer) fail(what.from.string() + " is a release that the library data does not have");
    }
    const Scan news = read_release(matcher, to);
    const Copy* fresh = biggest(news, &lib);
    if (!fresh) fail("no " + lib.name + " found in " + what.to.string());
    const std::vector<std::uint32_t> old_releases = releases_of(*old, matches(olds, lib)), new_releases = releases_of(*fresh, matches(news, lib));
    const std::string old_name = label_of(*old, old_releases, from), new_name = label_of(*fresh, new_releases, to);
    if (new_releases == old_releases && !old_releases.empty()) fail("both folders hold " + lib.name + " " + old_name);

    Copy whole;
    const std::vector<std::string> others = choose_copy(mine, lib, what.project, whole);
    const Copy* copy = &whole;
    auto other_release = [&] {
        const std::string place = copy_folder(*copy);
        fail((place == "." ? what.project.string() : place) + " is " + lib.name + " " + copy_version(*copy) + ", and " + what.from.string() + " is " + old_name +
             ". Get the release the copy comes from: " + lib.home);
    };
    if (copy->known != State::same) other_release();
    if (!copy->releases.empty() && !old_releases.empty() &&
        std::none_of(copy->releases.begin(), copy->releases.end(), [&](std::uint32_t r) {
            return std::find(old_releases.begin(), old_releases.end(), r) != old_releases.end();
        }))
        other_release();

    const Files my_files = files_in(project), old_files = files_in(from), new_files = files_in(to);
    std::map<std::uint32_t, std::vector<std::string>> old_by, new_by;
    std::map<std::string, const FileMatch*> old_match, my_match;
    for (const FileMatch* m : matches(olds, lib)) {
        old_match[m->path] = m;
        old_by[m->file].push_back(m->path);
    }
    for (const FileMatch* m : matches(news, lib)) new_by[m->file].push_back(m->path);
    for (const FileMatch& m : copy->files) my_match[m.path] = &m;
    std::set<std::string> elsewhere;       // files of another copy
    for (const FileMatch* m : matches(mine, lib))
        if (!my_match.count(m->path)) elsewhere.insert(m->path);

    // Which file of the old release a file of the project comes from. The library data
    // knows it for code. The other files are looked for in the folders this gives.
    std::map<std::string, std::string> base;
    std::map<std::string, std::map<std::string, std::size_t>> votes;
    for (const FileMatch& m : copy->files) {
        if (m.state == State::part) continue;
        if (auto k = old_by.find(m.file); k != old_by.end()) {
            base[m.path] = pick(k->second, m.path);
            ++votes[folder_of(m.path)][folder_of(base[m.path])];
        }
    }
    if (base.empty())
        fail(what.from.string() + " has none of the files of the copy, such as " + copy->files.front().path +
             ". A library's downloads can have others than its repository");
    std::map<std::string, std::string> folders;
    std::set<std::string> shared_folders;  // where one file of the library is alone among others
    for (auto& [at, v] : votes) {
        std::size_t n = 0;
        for (auto& [to_folder, k] : v) n += k;
        if (n == 1) shared_folders.insert(at);
        folders[at] = std::max_element(v.begin(), v.end(), [](auto& a, auto& b) { return a.second < b.second; })->first;
    }

    Output output(out);
    std::string details;
    Rows gone{"not in " + new_name + " any more, so not written", {}}, own{"only in your project, not written", {}},
        built{"made by the build, so make it again from " + new_name, {}}, added{"new in " + new_name + " and not in your copy", {}},
        moved{"has moved upstream", {}};
    std::size_t plain = 0, carried = 0, conflicts = 0, known = 0, refused = 0, layout = 0;
    std::set<std::string> written, targets, target_folders;
    auto refuse = [&](const std::string& path, const std::string& why) {
        ++refused;
        details += "  " + shown(path) + ": not written, " + why + "\n";
    };

    for (const auto& [path, at] : my_files) {
        if (elsewhere.count(path)) continue;
        const auto matched = my_match.find(path);
        const FileMatch* m = matched == my_match.end() || matched->second->state == State::part ? nullptr : matched->second;
        std::string from_path;
        bool guessed = false, crowd = false;
        if (auto b = base.find(path); b != base.end()) {
            from_path = b->second;
        } else {
            for (std::string up = folder_of(path);; up = folder_of(up.substr(0, up.size() - 1))) {
                if (auto f = folders.find(up); f != folders.end()) {
                    from_path = f->second + path.substr(up.size());
                    guessed = true;
                    crowd = shared_folders.count(up) > 0;
                    break;
                }
                if (up.empty()) break;
            }
            if (!guessed) continue;
            if (!old_files.count(from_path)) {
                if (m) refuse(path, "because " + old_name + " does not have it");
                else if (!crowd) own.names.push_back(path);
                continue;
            }
        }
        const std::optional<std::string> my_text = read_file(at), old_text = read_file(old_files.at(from_path));
        if (!old_text) fail("cannot read " + old_files.at(from_path).string());
        if (!my_text) {
            refuse(path, "because it cannot be read or is too big");
            continue;
        }
        const bool text = is_text(*my_text) && is_text(*old_text);
        bool untouched = *my_text == *old_text || (text && with_line_ends(*old_text, *my_text) == *my_text);
        if (guessed && !untouched && (!text || my_text->size() > kMerged || alike(*my_text, *old_text) < kAlike)) {
            // The same name, but is it the same file?
            if (matched != my_match.end() || !text) refuse(path, "because it has too little in common with the one in " + old_name);
            else if (!crowd) own.names.push_back(path);
            continue;
        }

        if (m && !untouched) {
            const UpstreamFile& uf = lib.files[m->file];
            const Version& v = uf.versions[m->version];
            const auto o_match = old_match.find(from_path);
            if (m->state == State::generated) {
                built.names.push_back(path);
                continue;
            }
            if (m->state == State::older || m->state == State::newer) {
                refuse(path, "because it states version " + shown(m->stated) + ", which the library data does not have");
                continue;
            }
            if (m->state == State::same) {
                const std::int32_t day = new_releases.empty() ? 0 : lib.releases[new_releases.back()].day;
                if (day && v.day > day && (o_match == old_match.end() || m->version != o_match->second->version)) {
                    refuse(path, "because it is newer than " + new_name + ": " + copy_origin(*copy, *m));
                    continue;
                }
                untouched = true;
            }
        }

        std::string to_path = new_files.count(from_path) ? from_path : "";
        if (to_path.empty())
            if (auto k = old_match.find(from_path); k != old_match.end())
                if (auto n = new_by.find(k->second->file); n != new_by.end()) to_path = pick(n->second, from_path);
        if (to_path.empty() || !new_files.count(to_path)) {
            if (untouched) gone.names.push_back(path);
            else refuse(path, "because " + new_name + " does not have it any more. Your edits in it are still to be moved");
            continue;
        }
        const std::optional<std::string> new_text = read_file(new_files.at(to_path));
        if (!new_text) fail("cannot read " + new_files.at(to_path).string());
        if (!untouched && std::max({my_text->size(), old_text->size(), new_text->size()}) > kMerged) {
            refuse(path, "because it has edits and is too big to merge");
            continue;
        }
        // What upstream did between the version a file comes from and the old release must
        // not look like an edit, or the merge would undo it.
        FileMatch near;
        if (m) near = *m;
        const auto known_as = old_match.find(from_path);
        if (!untouched && known_as != old_match.end() && (!m || m->file != known_as->second->file)) {
            near.file = known_as->second->file;
            near.version = closest(lib, near.file, *my_text);
        }
        if (!untouched && (m || known_as != old_match.end()) && differs_by_upstream(lib, near, *my_text, *old_text, *new_text)) {
            refuse(path, "because it comes from " + copy_origin(*copy, near) + " and not from " + old_name);
            continue;
        }
        if (!untouched && !(text && is_text(*new_text))) {
            refuse(path, "because it is no text and has edits");
            continue;
        }
        std::string result = path;
        if (base_name(path) == base_name(from_path)) result = folder_of(path) + base_name(to_path);
        targets.insert(to_path);
        if (!shared_folders.count(folder_of(path))) target_folders.insert(folder_of(to_path));
        if (written.count(result) || (result != path && my_files.count(result))) {
            refuse(path, "because another file is already called " + shown(result));
            continue;
        }
        written.insert(result);
        if (to_path != from_path) moved.names.push_back(path + " (" + to_path + ")");
        if (untouched) {
            output.write(result, text && is_text(*new_text) ? with_line_ends(*new_text, *my_text) : *new_text, at);
            ++plain;
            continue;
        }
        const Merged r = merge_lines(*old_text, *my_text, *new_text, "yours", new_name, is_code(at));
        output.write(result, r.text, at);
        layout += r.layout;
        if (r.parts.empty()) {
            ++plain;
            continue;
        }
        std::size_t here = 0;
        for (const MergePart& p : r.parts) {
            carried += p.kind == MergePart::carried;
            known += p.kind == MergePart::theirs_too;
            conflicts += p.kind == MergePart::conflict;
        }
        details += "  " + shown(result) + ": " + plural(r.parts.size(), "edit") + "\n";
        const auto starts = line_starts(*my_text, r.parts);
        for (std::size_t i = 0; i < r.parts.size(); ++i) {
            const MergePart& p = r.parts[i];
            // Conflicts are always shown, they are what is left to do.
            if (!what.all && here >= kList && p.kind != MergePart::conflict && !p.twice) continue;
            ++here;
            details += "    " + std::to_string(p.line) + ": ";
            if (p.kind == MergePart::conflict) details += "conflict, " + new_name + " changed this place too";
            else if (p.kind == MergePart::theirs_too) details += new_name + " has it too";
            else if (p.twice) details += "carried over, but look at it: " + new_name + " has it in another place";
            else details += "carried over";
            if (p.added) details += starts[i].empty() ? "" : "  " + starts[i];
            else details += ", " + plural(p.removed, "line") + " taken out";
            details += "\n";
        }
        if (here < r.parts.size()) details += "    and " + plural(r.parts.size() - here, "more edit") + "\n";
    }
    for (const auto& [path, at] : new_files) {
        if (old_files.count(path) || targets.count(path) || !target_folders.count(folder_of(path)) || !is_code(at)) continue;
        added.names.push_back(path);
    }
    if (written.empty()) {
        o << details;
        for (const Rows* r : {&gone, &built, &own}) r->print(o, what.all);
        fail("nothing was written");
    }
    output.finish();

    const std::string place = copy_folder(*copy);
    o << shown(place == "." ? what.project.string() : place) << ": " << lib.name << " " << copy_version(*copy) << ", to go to " << new_name << "\n";
    if (!old_releases.empty() && !new_releases.empty() && lib.releases[new_releases.back()].day < lib.releases[old_releases.back()].day)
        o << "  " << new_name << " is older than " << old_name << "\n";
    if (fresh->known == State::newer) o << "  " << new_name << " is newer than the library data\n";
    for (const std::string& other : others) o << "  " << shown(other) << ": another copy, left alone\n";
    std::vector<std::string> odd;
    for (const FileMatch* m : matches(news, lib))
        if (m->state == State::changed && fresh->known != State::newer) odd.push_back(m->path);
    if (!odd.empty())
        o << "  look at " << shown(what.to.string()) << ": " << plural(odd.size(), "file") << " in it, such as " << shown(odd.front()) << ", "
          << (odd.size() == 1 ? "is" : "are") << " in no release known\n";
    if (plain) o << "  " << plural(plain, "file") << " without edits, as in " << new_name << "\n";
    if (layout) o << "  " << plural(layout, "line") << (layout == 1 ? " differs" : " differ") << " from " << old_name << " in blanks only, so the blanks of " << new_name << " are in the result\n";
    o << details;
    for (const Rows* r : {&moved, &gone, &built, &added, &own}) r->print(o, what.all);
    for (const std::string& u : mine.unread) o << "not checked: " << shown(u) << "\n";
    o << plural(written.size(), "file") << " written to " << shown(what.out.string()) << ": " << plural(carried, "edit") << " carried over, ";
    if (known) o << known << " that " << new_name << " has too, ";
    o << (conflicts ? plural(conflicts, "conflict") : "no conflict");
    if (refused) o << ", " << plural(refused, "file") << " left to you";
    o << ".\nA merge without a conflict can still be wrong. Build it and run your tests.\n";
    return conflicts || refused ? 1 : mine.unread.empty() ? 0 : 2;
}

} // namespace rsc

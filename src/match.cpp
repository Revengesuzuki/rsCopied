// SPDX-License-Identifier: GPL-3.0-or-later
#include "match.hpp"

#include <algorithm>
#include <atomic>
#include <exception>
#include <fstream>
#include <iterator>
#include <map>
#include <mutex>
#include <optional>
#include <set>
#include <stdexcept>
#include <thread>
#include <tuple>
#include <unordered_map>
#include <unordered_set>

#include "units.hpp"

namespace fs = std::filesystem;

namespace rsc {
namespace {

constexpr std::uintmax_t kBiggest = 128u << 20;
constexpr std::uintmax_t kHeavy = 4u << 20;  // files from this size on are read one at a time, to save memory
constexpr std::uint32_t kTelling = 10;   // characters before a unit says anything about its origin
constexpr std::uint32_t kFaint = 10;     // fewer telling units in common than this need a second file to go with them
constexpr std::ptrdiff_t kCandidates = 10;  // files compared in full, zlib alone has seven relatives
constexpr double kAlike = 0.7;           // share of units two versions of one file have in common
constexpr double kNear = 0.1;            // how much less a version may have and still be about as close

const std::set<std::string>& extensions() {
    static const std::set<std::string> e{".c",   ".h",   ".cc",  ".cpp", ".cxx", ".hh",  ".hpp", ".hxx",
                                         ".inl", ".inc", ".ipp", ".tcc", ".m",   ".mm",  ".in",  ".c++",
                                         ".h++", ".C",   ".H"};
    return e;
}

// In UTF-8, where the system has it. Windows allows names that are no text at all.
std::string text_of(const fs::path& p) {
    try {
        return p.generic_string();
    } catch (const std::exception&) {
        std::string s;
        for (wchar_t c : p.generic_wstring()) s += c >= 0x20 && c < 0x7f ? static_cast<char>(c) : '?';
        return s;
    }
}

// False if there was an error on the way.
bool read_text(const fs::path& p, std::string& text) {
    std::ifstream f(p, std::ios::binary);
    text.assign(std::istreambuf_iterator<char>(f), {});
    return f || f.eof();
}

struct Place {
    std::uint32_t lib, file;
    bool operator<(const Place& o) const { return std::tie(lib, file) < std::tie(o.lib, o.file); }
    bool operator==(const Place& o) const = default;
};

std::string base_name(const std::string& path) { return path.substr(path.rfind('/') + 1); }

std::string folder_of(const std::string& path) { return path.substr(0, path.rfind('/') + 1); }

// C code is often renamed to .cpp when it is pasted in.
std::string stem(const std::string& path) {
    std::string n = base_name(path);
    return n.substr(0, n.find('.'));
}

// Folder that would hold the library's top folder if path is a copy of upstream.
std::string root_of(std::string path, std::string upstream) {
    auto up = [](std::string& p) {
        std::size_t cut = p.rfind('/');
        p.resize(cut == std::string::npos ? 0 : cut);
    };
    bool named = stem(path) == stem(upstream);
    up(path);
    up(upstream);
    while (named && !path.empty() && !upstream.empty() && base_name(path) == base_name(upstream)) {
        up(path);
        up(upstream);
    }
    return path.empty() ? "." : path;
}

// Calls fn(0) to fn(n - 1) on every core. An exception in one of them ends up here.
template <class Fn>
void in_parallel(std::size_t n, Fn fn) {
    std::atomic<std::size_t> next{0};
    std::mutex lock;
    std::exception_ptr failed;
    auto work = [&] {
        for (std::size_t i; (i = next++) < n;) {
            try {
                fn(i);
            } catch (...) {
                std::lock_guard g(lock);
                if (!failed) failed = std::current_exception();
            }
        }
    };
    std::vector<std::thread> pool;
    try {
        for (std::size_t i = 1; i < std::min<std::size_t>(n, std::thread::hardware_concurrency()); ++i) pool.emplace_back(work);
    } catch (const std::exception&) {
        // Not allowed that many threads. The ones there are do the work.
    }
    work();
    for (auto& t : pool) t.join();
    if (failed) std::rethrow_exception(failed);
}

} // namespace

bool is_code(const fs::path& p) { return extensions().count(text_of(p.extension())) > 0; }

// Which upstream files ever had a unit. A sorted table with a second one that says
// where each range of hashes starts: quicker to fill than a hash map.
struct Matcher::Index {
    static constexpr int kSlotBits = 18;

    std::vector<std::uint64_t> units;  // sorted, one for each place
    std::vector<Place> places;
    std::vector<std::uint32_t> slots;  // where the units with these top bits start
    std::unordered_map<std::uint64_t, std::vector<Place>> codes;

    static std::size_t slot(std::uint64_t unit) { return static_cast<std::size_t>(unit >> (kUnitBits - kSlotBits)); }

    template <class Fn>
    void each_place(std::uint64_t unit, Fn fn) const {
        auto end = units.begin() + slots[slot(unit) + 1];
        for (auto i = std::lower_bound(units.begin() + slots[slot(unit)], end, unit); i != end && *i == unit; ++i)
            fn(places[static_cast<std::size_t>(i - units.begin())]);
    }
};

namespace {

struct Candidate {
    Place at;
    std::uint32_t version = 0;
    std::uint32_t shared = 0;     // units in common, repeats counted
    std::uint32_t telling = 0;    // different ones that say something about the origin, numbers aside
    bool exact = false;
    bool outside = false;         // states a version from outside the known range
    double name = 0;              // 1 if only the ending differs, 1.5 for the same name
    double alike = 0;
    std::string stated;           // the version the project's file states, by this library's rules
};

struct Pending {
    fs::path at;
    std::string path;
    Source source;                // without units if no candidate is close
    std::uint32_t units = 0;
    std::vector<Candidate> candidates;
};

// Finds the version of c.at that has the most in common with the units.
void closest(const Data& d, const std::vector<Unit>& units, Candidate& c, std::vector<double>* all = nullptr) {
    const Library& lib = d.libraries[c.at.lib];
    const UpstreamFile& uf = lib.files[c.at.file];
    // How often the project's file has each of the library's units.
    std::unordered_map<std::uint64_t, std::uint32_t> mine;
    for (const Unit& u : units) ++mine[u.hash];
    std::vector<std::uint32_t> have(lib.units.size()), left;
    std::vector<std::uint32_t> touched;
    for (std::uint32_t u = 0; u < lib.units.size(); ++u)
        if (auto k = mine.find(lib.units[u]); k != mine.end()) {
            have[u] = k->second;
            touched.push_back(u);
        }
    left = have;
    bool any = false;
    lib.each_version(uf, [&](std::uint32_t v, const std::vector<std::uint32_t>& seq) {
        std::uint32_t shared = 0;
        for (std::uint32_t u : seq)
            if (left[u]) --left[u], ++shared;
        for (std::uint32_t u : touched) left[u] = have[u];
        double alike = double(shared) / double(std::max(seq.size(), units.size()));
        if (all) all->push_back(alike);
        // Ties go to the version that was released.
        bool released = false;
        if (any && alike == c.alike)
            released = std::any_of(uf.runs.begin(), uf.runs.end(), [&](const ReleaseRun& r) { return r.version == v; });
        if (!any || alike > c.alike || released) {
            c.version = v;
            c.shared = shared;
            c.alike = alike;
            any = true;
        }
    });
}

// 5.0 and 5.00 are the same as 5.
bool before(std::string_view a, std::string_view b) {
    auto cut = [](std::string_view s) {
        for (std::size_t p; (p = s.rfind('.')) != std::string_view::npos && s.find_first_not_of('0', p + 1) == std::string_view::npos;)
            s = s.substr(0, p);
        return s;
    };
    return natural_less(cut(a), cut(b));
}

bool is_number(std::string_view s) { return !s.empty() && s[0] >= '0' && s[0] <= '9'; }

// Is the stated version from before or after all versions known of this file? bound
// is then the nearest known one.
State side_of(const Library& lib, const UpstreamFile& uf, const std::string& stated, std::string& bound) {
    if (!is_number(stated)) return State::same;
    std::string_view low, high;
    for (const Version& v : uf.versions) {
        std::string_view s = lib.strings[v.stated];
        if (!is_number(s)) continue;
        if (low.empty() || before(s, low)) low = s;
        if (high.empty() || before(high, s)) high = s;
    }
    if (low.empty()) return State::same;
    if (before(stated, low)) return bound = low, State::older;
    // A fork may well write 1.3-ours into its copy of 1.2.
    bool plain = stated.find_first_not_of("0123456789.") == std::string::npos;
    if (plain && before(high, stated)) return bound = high, State::newer;
    return State::same;
}

// Whatever is different about a file from outside the known range may be upstream's.
void place_outside(const Library& lib, const UpstreamFile& uf, const std::vector<double>& alike, FileMatch& m) {
    std::string bound;
    State side = side_of(lib, uf, m.stated, bound);
    if (side == State::same) return;
    // Somebody who counts the versions of a fork from 1 again is not older.
    double most = 0, at_edge = 0;
    for (std::size_t v = 0; v < alike.size(); ++v) {
        most = std::max(most, alike[v]);
        if (lib.strings[uf.versions[v].stated] == bound) at_edge = std::max(at_edge, alike[v]);
    }
    if (most >= kAlike && at_edge + kNear < most) return;
    m.state = side;
    m.bound = bound;
}

// A copy that is too old or too new as a whole: files that state no version go with
// the ones that do.
void settle_outside(Copy& c) {
    const Library& lib = *c.library;
    for (State side : {State::older, State::newer}) {
        const FileMatch* sign = nullptr;
        for (const FileMatch& m : c.files)
            if (m.state == side) sign = &m;
        if (!sign) continue;
        std::size_t whole = 0, outside = 0;
        std::uint32_t edge = UINT32_MAX;
        for (FileMatch& m : c.files) {
            const UpstreamFile& uf = lib.files[m.file];
            double alike = double(m.shared) / std::max(uf.versions[m.version].size, m.units);
            if (m.state == State::changed && m.stated.empty() && (side == State::older ? m.first : m.last) + kNear >= alike) {
                m.state = side;
                m.edits.clear();
            }
            whole += m.state != State::part;
            if (m.state != side) continue;
            ++outside;
            for (const ReleaseRun& r : uf.runs) {
                if (m.bound.empty() || lib.strings[uf.versions[r.version].stated] != m.bound) continue;
                std::uint32_t at = side == State::older ? r.first : r.first + r.count - 1;
                if (edge == UINT32_MAX || (side == State::older ? at < edge : at > edge)) edge = at;
            }
        }
        if (outside * 2 <= whole) continue;
        c.known = side;
        c.edge = edge;
        c.bound = edge == UINT32_MAX ? sign->bound : lib.releases[edge].label;
    }
}

} // namespace

Matcher::Matcher(const Data& d) : index_(std::make_unique<Index>()), data_(d) {
    using Entry = std::pair<std::uint64_t, Place>;
    std::vector<std::vector<Entry>> found(d.libraries.size());
    in_parallel(d.libraries.size(), [&](std::size_t l) {
        const Library& lib = d.libraries[l];
        std::vector<std::uint32_t> seen(lib.units.size(), UINT32_MAX);
        std::vector<char> foreign(lib.units.size());
        for (std::uint32_t u : lib.borrowed) foreign[u] = 1;
        for (std::uint32_t f = 0; f < lib.files.size(); ++f)
            if (!lib.files[f].theirs) lib.each_added_run(lib.files[f], [&](std::uint32_t first, std::uint32_t n) {
                for (std::uint32_t u = first; u < first + n; ++u) {
                    if (seen[u] == f || foreign[u]) continue;
                    seen[u] = f;
                    found[l].push_back({lib.units[u], {static_cast<std::uint32_t>(l), f}});
                }
            });
    });
    std::size_t versions = 0;
    for (const Library& lib : d.libraries)
        for (const UpstreamFile& f : lib.files) versions += f.versions.size();
    index_->codes.reserve(versions);
    for (std::uint32_t l = 0; l < d.libraries.size(); ++l)
        for (std::uint32_t f = 0; f < d.libraries[l].files.size(); ++f)
            for (const Version& v : d.libraries[l].files[f].versions) {
                auto& p = index_->codes[v.code];
                if (p.empty() || !(p.back() == Place{l, f})) p.push_back({l, f});
            }

    // Sort by the top bits first, then every small range on its own.
    auto& slots = index_->slots;
    slots.assign((std::size_t(1) << Index::kSlotBits) + 1, 0);
    for (const auto& part : found)
        for (const Entry& e : part) ++slots[Index::slot(e.first) + 1];
    for (std::size_t i = 1; i < slots.size(); ++i) slots[i] += slots[i - 1];
    std::vector<Entry> all(slots.back());
    std::vector<std::uint32_t> next(slots.begin(), slots.end() - 1);
    for (auto& part : found) {
        for (const Entry& e : part) all[next[Index::slot(e.first)]++] = e;
        part = {};
    }
    index_->units.resize(all.size());
    index_->places.resize(all.size());
    constexpr std::size_t kStep = 4096;
    in_parallel((slots.size() - 1) / kStep, [&](std::size_t step) {
        for (std::size_t i = step * kStep; i < (step + 1) * kStep; ++i)
            std::sort(all.begin() + slots[i], all.begin() + slots[i + 1]);
        for (std::size_t i = slots[step * kStep]; i < slots[(step + 1) * kStep]; ++i)
            std::tie(index_->units[i], index_->places[i]) = all[i];
    });
}

Matcher::~Matcher() = default;

Scan Matcher::scan(const fs::path& root) const {
    Scan out;
    std::vector<fs::path> todo;
    std::error_code ec;
    auto note = [&](const fs::path& p, const std::string& why) {
        out.unread.push_back(text_of(p.lexically_relative(root)) + ": " + why);
    };
    fs::recursive_directory_iterator it(root, ec), end;
    if (ec) throw std::runtime_error("cannot open " + root.string() + ": " + ec.message());
    while (it != end) {
        const fs::directory_entry& e = *it;
        std::error_code err;
        fs::file_status st = e.symlink_status(err);
        if (err) {
            note(e.path(), err.message());
            it.disable_recursion_pending();
        } else if (fs::is_directory(st)) {
            if (e.path().filename() == ".git") it.disable_recursion_pending();
            else if (fs::directory_iterator(e.path(), err); err) {
                note(e.path(), err.message());
                it.disable_recursion_pending();
            }
        } else if (fs::is_regular_file(st) && is_code(e.path())) {
            if (e.file_size(err) > kBiggest || err) note(e.path(), err ? err.message() : "too big");
            else todo.push_back(e.path());
        }
        it.increment(ec);
        if (ec) {
            note(root, "stopped listing files: " + ec.message());
            break;
        }
    }
    std::sort(todo.begin(), todo.end());
    out.files = todo.size();

    std::vector<Pending> found;
    std::mutex lock, heavy;

    auto look = [&](const fs::path& p) {
        std::unique_lock alone(heavy, std::defer_lock);
        std::error_code err;
        if (fs::file_size(p, err) >= kHeavy && !err) alone.lock();
        std::string text;
        Pending x;
        x.at = p;
        x.path = text_of(p.lexically_relative(root));
        if (!read_text(p, text)) {
            std::lock_guard g(lock);
            out.unread.push_back(x.path + ": cannot be read");
            return;
        }
        x.source = split_units(text);
        const auto& units = x.source.units;
        if (units.empty()) return;
        x.units = static_cast<std::uint32_t>(units.size());
        const std::string name = base_name(x.path);

        // Two projects can have the same table without one being a copy, so rows
        // of numbers only count in a file with the right name.
        struct Votes {
            std::uint32_t words = 0, all = 0;
        };
        std::map<Place, Votes> votes;
        std::unordered_set<std::uint64_t> once;
        Votes telling;
        for (const Unit& u : units) {
            if (u.size < kTelling || u.include || !once.insert(u.hash).second) continue;
            ++telling.all;
            telling.words += u.words;
            index_->each_place(u.hash, [&](Place at) {
                Votes& v = votes[at];
                ++v.all;
                v.words += u.words;
            });
        }
        std::vector<std::pair<std::uint32_t, Place>> order;
        if (auto k = index_->codes.find(x.source.code); k != index_->codes.end())
            for (Place at : k->second) {
                bool named = stem(data_.libraries[at.lib].files[at.file].path) == stem(name);
                // A handful of lines proves nothing unless the name fits too.
                if (telling.words >= 5 || (telling.all >= 2 && named)) order.push_back({UINT32_MAX, at});
            }
        bool exact = !order.empty();
        // A much older version can have little in common with the ones known. Its name
        // and the version it states make up for that.
        std::set<Place> outside;
        for (auto [at, v] : votes) {
            const Library& lib = data_.libraries[at.lib];
            const UpstreamFile& uf = lib.files[at.file];
            bool named = stem(uf.path) == stem(name);
            std::uint32_t n = named ? v.all : v.words;
            if (n >= 5 && base_name(uf.path) == name) {
                std::string bound;
                if (side_of(lib, uf, stated_version(lib.rules, name, text), bound) != State::same) outside.insert(at);
            }
            if (n >= 20 || (named && n >= 5 && n * 2 >= telling.all) || outside.count(at)) order.push_back({n, at});
        }
        if (order.empty()) return;
        // If two libraries have the same file, the first in the list goes first.
        std::stable_sort(order.begin(), order.end(), [](auto& a, auto& b) { return b.first < a.first; });
        if (exact)
            order.erase(std::find_if(order.begin(), order.end(), [](auto& o) { return o.first != UINT32_MAX; }), order.end());
        else if (std::ssize(order) > kCandidates)
            order.erase(std::remove_if(order.begin() + kCandidates, order.end(),
                                       [&](auto& o) { return !outside.count(o.second); }), order.end());

        for (auto [n, at] : order) {
            const UpstreamFile& uf = data_.libraries[at.lib].files[at.file];
            Candidate c;
            c.at = at;
            c.outside = outside.count(at) > 0;
            c.name = base_name(uf.path) == name ? 1.5 : stem(uf.path) == stem(name) ? 1 : 0;
            if (n == UINT32_MAX) {
                c.exact = true;
                c.alike = 1;
                c.shared = static_cast<std::uint32_t>(units.size());
                for (std::uint32_t v = 0; v < uf.versions.size(); ++v)
                    if (uf.versions[v].code == x.source.code) c.version = v;
                x.candidates.push_back(c);
                continue;
            }
            c.telling = votes.at(at).words;
            closest(data_, units, c);
            double inside = double(c.shared) / double(std::min<std::size_t>(uf.versions[c.version].size, units.size()));
            // Part of a file is only a sign if it is more than a table everybody has.
            bool some = n >= 40 && inside >= 0.5 && votes.at(at).words >= kFaint;
            if (c.alike >= kAlike || some || outside.count(at)) x.candidates.push_back(c);
        }
        if (x.candidates.empty()) return;
        // A project can have many big files, so keep only what is needed later.
        for (Candidate& c : x.candidates) c.stated = stated_version(data_.libraries[c.at.lib].rules, name, text);
        if (std::none_of(x.candidates.begin(), x.candidates.end(), [](const Candidate& c) { return c.alike >= kAlike; }))
            x.source.units = {};
        std::lock_guard g(lock);
        found.push_back(std::move(x));
    };

    in_parallel(todo.size(), [&](std::size_t i) {
        try {
            look(todo[i]);
        } catch (const std::exception& e) {
            std::lock_guard g(lock);
            out.unread.push_back(text_of(todo[i].lexically_relative(root)) + ": " + e.what());
        }
    });
    std::sort(found.begin(), found.end(), [](auto& a, auto& b) { return a.path < b.path; });
    std::sort(out.unread.begin(), out.unread.end());

    // Some files are shared between libraries. Give each to the library that
    // already has the most files in the same place.
    std::map<std::pair<std::uint32_t, std::string>, double> weight;
    auto root_for = [&](const Pending& x, const Candidate& c) {
        return root_of(x.path, data_.libraries[c.at.lib].files[c.at.file].path);
    };
    for (const Pending& x : found) {
        std::set<std::pair<std::uint32_t, std::string>> seen;
        for (const Candidate& c : x.candidates)
            if (c.alike >= kAlike && seen.insert({c.at.lib, root_for(x, c)}).second)
                weight[{c.at.lib, root_for(x, c)}] += c.exact ? 1 : c.alike * 0.9;
    }
    std::map<std::string, double> heaviest;
    for (auto& [k, w] : weight) heaviest[k.second] = std::max(heaviest[k.second], w);
    std::map<std::pair<std::uint32_t, std::string>, Copy> copies;
    std::vector<const Candidate*> picks;
    std::map<std::pair<std::uint32_t, std::string>, std::size_t> placed;
    for (const Pending& x : found) {
        const Candidate* best = nullptr;
        double top = -1, most = 0;
        for (const Candidate& c : x.candidates) {
            std::string at = root_for(x, c);
            double s = (c.alike >= kAlike ? 10 : 0) + (c.exact ? 20 : c.alike * 20) + c.name;
            const Library& lib = data_.libraries[c.at.lib];
            if ((lib.fork || c.outside) && !c.exact) s -= 1;
            if (lib.files[c.at.file].theirs) s -= 1;
            if ((at == "." ? "" : at + "/") + lib.files[c.at.file].path == x.path) s += 0.25;
            double here = weight[{c.at.lib, at}];
            if (heaviest[at] > 0) s += 3 * here / heaviest[at];
            // One library can have the same file in two places.
            if (s > top || (s == top && here > most)) top = s, most = here, best = &c;
        }
        picks.push_back(best);
        if (best->alike >= kAlike) ++placed[{best->at.lib, root_for(x, *best)}];
    }
    for (std::size_t n = 0; n < found.size(); ++n) {
        Pending& x = found[n];
        const Candidate* best = picks[n];
        // One odd file in a folder full of another library belongs to that library,
        // even if a fork has the very same edit. An overlay never has more files.
        std::string at = root_for(x, *best);
        std::size_t own = placed[{best->at.lib, at}];
        std::optional<Candidate> moved;
        std::string text;
        auto again = [&] {
            if (text.empty() && read_text(x.at, text) && x.source.units.empty()) x.source.units = split_units(text).units;
        };
        for (std::uint32_t l = 0; l < data_.libraries.size(); ++l) {
            auto w = placed.find({l, at});
            if (l == best->at.lib || w == placed.end() || w->second < std::max<std::size_t>(4, 3 * own)) continue;
            if (best->exact && data_.libraries[best->at.lib].overlay) break;
            const Library& lib = data_.libraries[l];
            for (std::uint32_t f = 0; f < lib.files.size(); ++f) {
                if (lib.files[f].theirs || base_name(lib.files[f].path) != base_name(x.path) ||
                    root_of(x.path, lib.files[f].path) != at) continue;
                again();
                Candidate c;
                c.at = {l, f};
                closest(data_, x.source.units, c);
                c.exact = lib.files[f].versions[c.version].code == x.source.code;
                if (c.alike < 0.9 || (moved && c.alike <= moved->alike)) continue;
                c.stated = stated_version(lib.rules, base_name(x.path), text);
                moved = c;
            }
        }
        if (moved) best = &*moved;
        const Library& lib = data_.libraries[best->at.lib];
        const UpstreamFile& uf = lib.files[best->at.file];
        FileMatch m;
        m.path = x.path;
        m.file = best->at.file;
        m.version = best->version;
        m.shared = best->shared;
        m.faint = !best->exact && !best->outside && !moved && best->telling < kFaint;
        m.code = x.source.code;
        m.units = x.units;
        m.stated = best->stated;
        if (best->exact) {
            const auto& t = uf.versions[m.version].texts;
            m.state = std::find(t.begin(), t.end(), static_cast<std::uint32_t>(x.source.text)) != t.end()
                          ? State::same
                          : State::layout;
        } else {
            std::vector<double> alike;
            if (best->alike >= kAlike) {
                Candidate all;
                all.at = best->at;
                closest(data_, x.source.units, all, &alike);
                m.first = static_cast<float>(alike.front());
                m.last = static_cast<float>(alike.back());
            }
            m.state = best->alike < kAlike ? State::part : State::changed;
            if (m.state == State::changed || best->name > 0) place_outside(lib, uf, alike, m);
        }
        if (m.state == State::changed) {
            auto is_template = [](const std::string& n) { return n.size() > 3 && n.compare(n.size() - 3, 3, ".in") == 0; };
            m.state = uf.built || (is_template(uf.path) && !is_template(x.path)) ? State::generated : State::changed;
            std::vector<std::uint64_t> theirs, mine;
            for (std::uint32_t u : lib.version_units(uf, m.version)) theirs.push_back(lib.units[u]);
            for (const Unit& u : x.source.units) mine.push_back(u.hash);
            std::vector<Hunk> hunks = diff(theirs, mine);
            if (!lib.settings.empty()) {
                auto allowed = [&](std::uint64_t from, std::uint64_t to) {
                    return std::any_of(lib.settings.begin(), lib.settings.end(), [&](const Setting& s) {
                        return s.from == from && s.to == to && s.file == base_name(uf.path);
                    });
                };
                std::erase_if(hunks, [&](const Hunk& h) {
                    std::uint32_t a = h.a0;
                    for (std::uint32_t b = h.b0; b < h.b1; ++b) {
                        if (a < h.a1 && allowed(theirs[a], mine[b])) ++a;
                        else if (!allowed(0, mine[b])) return false;
                    }
                    return a == h.a1;
                });
                if (hunks.empty()) m.state = State::generated;
            }

            // Did upstream later make the same change?
            std::unordered_set<std::uint64_t> before(theirs.begin(), theirs.end());
            std::vector<std::vector<std::uint64_t>> want(hunks.size());
            std::vector<char> later(hunks.size(), 0);
            for (std::size_t i = 0; i < hunks.size(); ++i)
                for (std::uint32_t j = hunks[i].b0; j < hunks[i].b1; ++j)
                    if (!before.count(mine[j])) want[i].push_back(mine[j]);
            lib.each_version(uf, [&](std::uint32_t v, const std::vector<std::uint32_t>& seq) {
                if (v <= m.version) return;
                std::unordered_set<std::uint64_t> has;
                for (std::uint32_t u : seq) has.insert(lib.units[u]);
                for (std::size_t i = 0; i < hunks.size(); ++i)
                    if (!later[i] && !want[i].empty() &&
                        std::all_of(want[i].begin(), want[i].end(), [&](auto h) { return has.count(h) > 0; }))
                        later[i] = 1;
            });
            const auto& us = x.source.units;
            for (std::size_t i = 0; i < hunks.size(); ++i) {
                const Hunk& h = hunks[i];
                Edit e;
                e.added = h.b1 - h.b0;
                e.removed = h.a1 - h.a0;
                e.line = h.b0 < us.size() ? us[h.b0].line : us.back().last;
                e.last = e.added ? us[h.b1 - 1].last : e.line;
                e.later_upstream = later[i];
                e.include_only = e.added > 0;
                for (std::uint32_t j = h.b0; j < h.b1; ++j) e.include_only = e.include_only && us[j].include;
                m.edits.push_back(e);
            }
        }
        auto key = std::pair{best->at.lib, m.state == State::part ? root_of(x.path, "") : root_for(x, *best)};
        Copy& c = copies[key];
        c.library = &lib;
        c.root = key.second;
        c.files.push_back(std::move(m));
    }

    // Files from two places upstream can end up in one folder. They are one copy.
    std::map<std::pair<const Library*, std::string>, Copy*> owner;
    std::vector<Copy*> large;
    for (auto& [key, c] : copies) large.push_back(&c);
    std::stable_sort(large.begin(), large.end(), [](const Copy* a, const Copy* b) { return a->files.size() > b->files.size(); });
    for (Copy* c : large) {
        Copy* into = nullptr;
        for (const FileMatch& m : c->files)
            if (m.state != State::part && !into)
                if (auto o = owner.find({c->library, folder_of(m.path)}); o != owner.end()) into = o->second;
        if (into) std::move(c->files.begin(), c->files.end(), std::back_inserter(into->files)), c->files.clear();
        for (const FileMatch& m : into ? into->files : c->files)
            if (m.state != State::part) owner.try_emplace({c->library, folder_of(m.path)}, into ? into : c);
    }
    // A class of six lines looks the same everywhere. On its own it is no copy.
    std::erase_if(copies, [](const auto& c) {
        return std::all_of(c.second.files.begin(), c.second.files.end(), [](const FileMatch& m) { return m.faint; });
    });

    for (auto& [key, c] : copies) {
        std::sort(c.files.begin(), c.files.end(), [](const FileMatch& a, const FileMatch& b) { return a.path < b.path; });
        settle_outside(c);
        // The release most files agree on. Edited files only break ties.
        const Library& lib = *c.library;
        std::vector<double> score(lib.releases.size());
        for (const FileMatch& m : c.files) {
            if (m.state == State::part || m.state == State::older || m.state == State::newer) continue;
            for (const ReleaseRun& r : lib.files[m.file].runs)
                if (r.version == m.version)
                    for (std::uint32_t i = 0; i < r.count; ++i) score[r.first + i] += m.state == State::changed ? 0.5 : 1;
        }
        double top = 0;
        for (double s : score) top = std::max(top, s);
        if (top > 0) {
            for (std::uint32_t i = 0; i < score.size(); ++i)
                if (score[i] == top) c.releases.push_back(i);
        }

        // Code taken between two releases fits neither. Say so instead of naming
        // the release a few untouched files happen to belong to.
        std::size_t whole = 0, fitting = 0, unreleased = 0;
        std::int32_t day = 0;
        bool header = false;
        for (const FileMatch& m : c.files) {
            if (m.state == State::part || m.state == State::older || m.state == State::newer) continue;
            const UpstreamFile& uf = lib.files[m.file];
            ++whole;
            const std::string& says = lib.strings[uf.versions[m.version].stated];
            if (!c.releases.empty() && lib.version_at(uf, c.releases.back()) == m.version) ++fitting;
            if (std::none_of(uf.runs.begin(), uf.runs.end(), [&](const ReleaseRun& r) { return r.version == m.version; })) {
                ++unreleased;
                if (uf.versions[m.version].day > day) {
                    day = uf.versions[m.version].day;
                    c.commit = uf.versions[m.version].commit;
                }
                if (!says.empty() && !header) header = true, c.stated = says;
            }
            if (c.stated.empty()) c.stated = says;
        }
        if (!lib.releases.empty() && unreleased && (header || fitting * 2 <= whole)) {
            c.releases.clear();
            c.snapshot = day;
        }
        if (c.known != State::same) {
            c.releases.clear();
            c.snapshot = 0;
            c.commit.clear();
        }
        out.copies.push_back(std::move(c));
    }
    std::sort(out.copies.begin(), out.copies.end(), [](const Copy& a, const Copy& b) {
        return std::tie(a.root, a.library->name) < std::tie(b.root, b.library->name);
    });
    return out;
}

} // namespace rsc

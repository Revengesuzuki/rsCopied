// SPDX-License-Identifier: GPL-3.0-or-later
// rscopied-build: turns upstream histories into the data file rscopied reads.
// Runs git, curl and cmake (to unpack archives).
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
#include <regex>
#include <set>
#include <sstream>
#include <stdexcept>
#include <thread>
#include <unordered_map>

#include "data.hpp"
#include "units.hpp"

#ifdef _WIN32
#define popen _popen
#define pclose _pclose
constexpr const char* kRead = "rb";
#else
constexpr const char* kRead = "r";
#endif

namespace fs = std::filesystem;
using namespace rsc;

namespace {

struct Join {
    std::string path;
    enum Kind { line, part, maybe, outside, inside };
    std::vector<std::pair<Kind, std::string>> pieces;
    std::set<std::string> drop;
    std::string border, erase, show;
};

struct GitSource {
    std::string url;
    std::optional<std::regex> tags;
    std::int32_t since = 0;
    std::vector<std::pair<std::string, std::string>> releases; // label, commit
    std::string browse;      // links into this history if there is more than one
};

struct Recipe {
    std::string name, home, browse, browse_commit;
    std::vector<GitSource> gits;
    std::string archives;
    std::regex files;
    std::optional<std::regex> built, borrowed, theirs, url_path;
    std::vector<std::pair<std::regex, std::string>> maps, archive_maps;
    std::vector<VersionRule> rules;
    std::vector<Setting> settings;
    std::vector<Join> joins;
    std::int32_t dates_from = 0;
    std::vector<std::int32_t> import_days;
    bool author_dates = false;
    bool fork = false, overlay = false;
};

std::string read_file(const fs::path& p) {
    std::ifstream f(p, std::ios::binary);
    if (!f) throw std::runtime_error("cannot read " + p.string());
    return {std::istreambuf_iterator<char>(f), {}};
}

std::vector<Recipe> read_recipes(const fs::path& p) {
    std::ifstream in(p);
    if (!in) throw std::runtime_error("cannot read " + p.string());
    std::vector<Recipe> out;
    std::string line;
    int no = 0;
    while (std::getline(in, line)) {
        ++no;
        std::size_t b = line.find_first_not_of(" \t");
        if (b == std::string::npos || line[b] == '#') continue;
        std::size_t sp = line.find(' ', b);
        std::string key = line.substr(b, sp - b);
        std::string value = sp == std::string::npos ? "" : line.substr(sp + 1);
        auto fail = [&](const char* why) -> std::runtime_error {
            return std::runtime_error(p.string() + ":" + std::to_string(no) + ": " + why);
        };
        if (key == "library") {
            out.emplace_back().name = value;
            continue;
        }
        if (out.empty()) throw fail("expected a library line first");
        Recipe& r = out.back();
        if (key == "home") r.home = value;
        else if (key == "browse") (r.gits.size() > 1 ? r.gits.back().browse : r.browse) = value;
        else if (key == "browse-commit") r.browse_commit = value;
        else if (key == "git") r.gits.push_back({value, {}, 0, {}, {}});
        else if (key == "tags" && !r.gits.empty()) r.gits.back().tags = std::regex(value);
        else if (key == "since" && !r.gits.empty()) r.gits.back().since = parse_day(value);
        else if (key == "release" && !r.gits.empty()) {
            std::size_t a = value.find(' ');
            if (a == std::string::npos) throw fail("release needs a label and a commit");
            r.gits.back().releases.push_back({value.substr(0, a), value.substr(a + 1)});
        } else if (key == "fork") r.fork = true;
        else if (key == "overlay") r.fork = r.overlay = true;
        else if (key == "archives") r.archives = value;
        else if (key == "url-path") r.url_path = std::regex(value);
        else if (key == "files") r.files = std::regex(value);
        else if (key == "built") r.built = std::regex(value);
        else if (key == "borrowed") r.borrowed = std::regex(value);
        else if (key == "theirs") r.theirs = std::regex(value);
        else if (key == "dates-from") r.dates_from = parse_day(value);
        else if (key == "import-day") r.import_days.push_back(parse_day(value));
        else if (key == "author-dates") r.author_dates = true;
        else if (key == "map" || key == "archive-map") {
            std::size_t a = value.find(" => ");
            if (a == std::string::npos) throw fail("map needs =>");
            (key == "map" ? r.maps : r.archive_maps).push_back({std::regex(value.substr(0, a)), value.substr(a + 4)});
        } else if (key == "version") {
            VersionRule v;
            std::size_t a = value.find(' '), c = value.find(' ', a + 1);
            if (a == std::string::npos || c == std::string::npos) throw fail("version needs FILE KIND TEXT");
            v.file = value.substr(0, a);
            std::string kind = value.substr(a + 1, c - a - 1), rest = value.substr(c + 1);
            if (kind == "after") {
                v.after = rest;
            } else if (kind == "define") {
                std::stringstream s(rest);
                for (std::string m; std::getline(s, m, ',');) v.macros.push_back(m);
            } else if (kind == "text" && rest.find(' ') != std::string::npos) {
                v.macros = {rest.substr(0, rest.find(' '))};
                v.after = rest.substr(rest.find(' ') + 1);
            } else {
                throw fail("version kind is define, after or text");
            }
            r.rules.push_back(std::move(v));
        } else if (key == "configure") {
            std::size_t a = value.find(' '), c = value.find(" => ", a);
            if (a == std::string::npos || c == std::string::npos) throw fail("configure needs FILE LINE => LINE");
            auto unit = [&](const std::string& s) -> std::uint64_t {
                auto units = split_units(s).units;
                if (units.size() > 1) throw fail("one statement on each side");
                return units.empty() ? 0 : units[0].hash;
            };
            r.settings.push_back({value.substr(0, a), unit(value.substr(a, c - a)), unit(value.substr(c + 4))});
        } else if (key == "join") {
            r.joins.emplace_back().path = value;
        } else if (!r.joins.empty() && key == "part") {
            r.joins.back().pieces.push_back({Join::part, value});
        } else if (!r.joins.empty() && key == "maybe") {
            r.joins.back().pieces.push_back({Join::maybe, value});
        } else if (!r.joins.empty() && key == "outside") {
            r.joins.back().pieces.push_back({Join::outside, value});
        } else if (!r.joins.empty() && key == "inside") {
            r.joins.back().pieces.push_back({Join::inside, value});
        } else if (!r.joins.empty() && key == "show") {
            r.joins.back().show = value;
        } else if (!r.joins.empty() && key == "border") {
            r.joins.back().border = value;
        } else if (!r.joins.empty() && key == "erase") {
            if (value.size() < 3 || value.front() != '"' || value.back() != '"') throw fail("erase needs quotes");
            r.joins.back().erase = value.substr(1, value.size() - 2);
        } else if (!r.joins.empty() && key == "line") {
            r.joins.back().pieces.push_back({Join::line, value});
        } else if (!r.joins.empty() && key == "drop") {
            r.joins.back().drop.insert(value);
        } else {
            throw fail("unknown line");
        }
    }
    return out;
}

std::string extension_of(const std::string& name) { return fs::path(name).extension().string(); }

bool is_digit(char c) { return c >= '0' && c <= '9'; }

std::string quote(const std::string& s) {
#ifdef _WIN32
    return "\"" + s + "\"";
#else
    std::string o = "'";
    for (char c : s) o += c == '\'' ? std::string("'\\''") : std::string(1, c);
    return o + "'";
#endif
}

// cmd.exe drops the outer pair of quotes from what it is given.
std::string shell(const std::string& cmd) {
#ifdef _WIN32
    return "\"" + cmd + "\"";
#else
    return cmd;
#endif
}

class Pipe {
public:
    explicit Pipe(const std::string& cmd) : cmd_(cmd), f_(popen(shell(cmd).c_str(), kRead)) {
        if (!f_) throw std::runtime_error("cannot run " + cmd);
    }
    Pipe(const Pipe&) = delete;
    Pipe& operator=(const Pipe&) = delete;
    ~Pipe() {
        if (f_) pclose(f_);
    }
    bool line(std::string& out) {
        out.clear();
        for (;;) {
            if (at_ == held_.size() && !fill()) return !out.empty();
            std::size_t e = held_.find('\n', at_);
            if (e != std::string::npos) {
                out.append(held_, at_, e - at_);
                at_ = e + 1;
                return true;
            }
            out.append(held_, at_);
            at_ = held_.size();
        }
    }
    std::string bytes(std::size_t n) {
        std::string s = held_.substr(at_, n);
        at_ += s.size();
        std::size_t have = s.size();
        s.resize(n);
        if (have < n && std::fread(s.data() + have, 1, n - have, f_) != n - have)
            throw std::runtime_error("short read from " + cmd_);
        return s;
    }
    void close() {
        int rc = pclose(f_);
        f_ = nullptr;
        if (rc != 0) throw std::runtime_error("failed: " + cmd_);
    }

private:
    bool fill() {
        held_.resize(1 << 16);
        held_.resize(std::fread(held_.data(), 1, held_.size(), f_));
        at_ = 0;
        return !held_.empty();
    }

    std::string cmd_, held_;
    std::size_t at_ = 0;
    std::FILE* f_;
};

void run(const std::string& cmd) {
    if (std::system(shell(cmd).c_str()) != 0) throw std::runtime_error("failed: " + cmd);
}

// One state of one upstream file.
struct Event {
    std::string key, before; // content ids
    std::string commit;
    std::int32_t day = 0;
    std::int32_t release = -1;
    std::string path;        // before map lines
};

struct Content {
    std::vector<std::uint32_t> units;
    std::uint64_t code = 0, text = 0;
    std::string stated;
};

class Builder {
public:
    Builder(const Recipe& r, fs::path cache, fs::path recipes)
        : r_(r), cache_(std::move(cache)), recipes_(std::move(recipes)) {
        lib_.name = r.name;
        lib_.home = r.home;
        lib_.browse = r.browse;
        lib_.fork = r.fork;
        lib_.overlay = r.overlay;
        lib_.browse_commit = r.browse_commit;
        lib_.rules = r.rules;
        lib_.settings = r.settings;
        lib_.strings.push_back("");
        strings_[""] = 0;
    }

    Library run() {
        for (std::size_t i = 0; i < r_.gits.size(); ++i) scan_git(i);
        if (!r_.archives.empty()) scan_archives();
        sort_releases();
        for (auto& [path, events] : events_) add_file(path, events);
        lib_.borrowed.assign(borrowed_.begin(), borrowed_.end());
        std::cerr << lib_.name << ": " << lib_.releases.size() << " releases, " << lib_.files.size()
                  << " files, " << versions_ << " versions, " << lib_.units.size() << " units, "
                  << (lib_.bytes.size() + lib_.units.size() * kUnitBytes) / 1024 << " KiB\n";
        return std::move(lib_);
    }

private:
    std::string slug(const std::string& url) const {
        std::string s = url.substr(url.find("//") + 2);
        for (char& c : s)
            if (c == '/' || c == ':') c = '_';
        return s;
    }

    bool borrowed(const std::string& path) const { return r_.borrowed && std::regex_search(path, *r_.borrowed); }
    bool wanted(const std::string& path) const { return borrowed(path) || std::regex_search(path, r_.files); }

    std::string usual_path(std::string path) const {
        for (const auto& [re, to] : r_.maps) path = std::regex_replace(path, re, to);
        return path;
    }

    std::int32_t add_release(const std::string& tag, const std::string& label, std::int32_t day) {
        bool imported = std::find(r_.import_days.begin(), r_.import_days.end(), day) != r_.import_days.end();
        lib_.releases.push_back({tag, label, day >= r_.dates_from && !imported ? day : 0});
        order_.push_back(day);
        return static_cast<std::int32_t>(lib_.releases.size() - 1);
    }

    void scan_git(std::size_t index) {
        const GitSource& src = r_.gits[index];
        fs::path dir = cache_ / slug(src.url);
        if (!fs::exists(dir)) {
            fs::path part = dir.string() + ".part";
            // Some servers turn a clone down when they are busy.
            for (int tries = 1;; ++tries) {
                fs::remove_all(part);
                try {
                    ::run("git clone -q --bare " + quote(src.url) + " " + quote(part.string()));
                    break;
                } catch (const std::exception&) {
                    if (tries == 3) throw;
                    std::this_thread::sleep_for(std::chrono::seconds(20 * tries));
                }
            }
            fs::rename(part, dir);
        }
        const std::string git = "git -C " + quote(dir.string()) + " ";
        std::map<std::string, std::vector<Event>> found;
        std::vector<std::pair<std::string, std::int32_t>> commits;

        // Merges only list files that differ from every parent.
        Pipe log(git + "-c core.quotepath=off log --branches --tags --date-order --reverse --raw "
                       "--no-abbrev --no-renames --diff-merges=combined --format=@%H%x20%cs");
        std::string line, commit;
        std::int32_t day = 0;
        while (log.line(line)) {
            if (line.empty()) continue;
            if (line[0] == '@') {
                commit = line.substr(1, 40);
                day = parse_day(line.substr(42, 10));
                if (day >= src.since) commits.push_back({commit, day});
                continue;
            }
            std::size_t parents = line.find_first_not_of(':');
            std::size_t tab = line.find('\t');
            if (parents == 0 || tab == std::string::npos || day < src.since) continue;
            std::string path = line.substr(tab + 1);
            if (!wanted(path)) continue;
            std::istringstream f(line.substr(parents, tab - parents));
            std::string mode, before, id;
            for (std::size_t i = 0; i <= parents; ++i) f >> mode;
            for (std::size_t i = 0; i <= parents; ++i) {
                before = i == 1 ? id : before;
                f >> id;
            }
            if (mode.compare(0, 3, "100") != 0 || id.find_first_not_of('0') == std::string::npos) continue;
            found[path].push_back({id, before, commit.substr(0, 10), day, -1, ""});
        }
        log.close();

        std::vector<std::pair<std::int32_t, std::string>> tagged; // release, revision
        auto tagged_as = [&](const std::string& rev, const std::string& tag, const std::string& label) {
            Pipe when(git + "log -1 --format=" + quote("%cs %as") + " " + quote(rev));
            when.line(line);
            std::int32_t d = parse_day(line.substr(0, 10));
            if (d < src.since) return;
            std::int32_t rel = add_release(tag, label, r_.author_dates ? parse_day(line.substr(11, 10)) : d);
            tagged.push_back({rel, rev});
            for (auto& [path, id] : tree(git, rev))
                if (wanted(path)) found[path].push_back({id, "", "", d, rel, ""});
        };
        if (src.tags) {
            std::vector<std::string> names;
            Pipe refs(git + "for-each-ref --format=" + quote("%(refname:strip=2)") + " refs/tags");
            while (refs.line(line)) names.push_back(line);
            refs.close();
            for (const std::string& tag : names) {
                std::smatch m;
                if (!std::regex_match(tag, m, *src.tags)) continue;
                std::string label = tag;
                for (std::size_t g = m.size(); g-- > 1;)
                    if (m[g].matched) label = m[g];
                // Tags like R_2_6_4 and VER-2-13-3.
                for (std::size_t i = 1; i + 1 < label.size(); ++i)
                    if ((label[i] == '_' || label[i] == '-') && is_digit(label[i - 1]) && is_digit(label[i + 1])) label[i] = '.';
                tagged_as("refs/tags/" + tag, tag, label);
            }
        }
        for (auto& [label, commit] : src.releases) tagged_as(commit, commit, label);

        // Read each content once, file by file.
        std::vector<std::string> ids;
        std::map<std::string, std::string> name_of; // content id -> a file name it had
        for (auto& [path, events] : found)
            for (Event& e : events)
                if (name_of.try_emplace(e.key, fs::path(path).filename().string()).second) ids.push_back(e.key);
        std::vector<Loaded> batch;
        std::size_t held = 0;
        ask(git, "--batch", ids, [&](std::size_t i, const std::string& answer, Pipe& p) {
            std::size_t a = answer.find(" blob ");
            if (a == std::string::npos) throw std::runtime_error("git has no blob " + ids[i]);
            batch.push_back({ids[i], name_of[ids[i]], p.bytes(std::stoull(answer.substr(a + 6))), {}, {}});
            p.bytes(1);
            held += batch.back().text.size();
            if (held > (64u << 20) || batch.size() == 512) {
                store(batch);
                batch.clear();
                held = 0;
            }
        });
        store(batch);
        for (auto& [path, events] : found) {
            if (borrowed(path)) {
                for (const Event& e : events) {
                    const auto& units = contents_.at(e.key).units;
                    borrowed_.insert(units.begin(), units.end());
                }
                continue;
            }
            std::string shown = path;
            if (!src.browse.empty()) shown = std::string(src.browse).replace(src.browse.find("{path}"), 6, path);
            for (Event& e : events) e.path = shown;
            auto& to = events_[usual_path(path)];
            to.insert(to.end(), events.begin(), events.end());
        }

        if (index == 0)
            for (const Join& j : r_.joins) add_joined(j, git, commits, tagged);
    }

    static std::vector<std::pair<std::string, std::string>> tree(const std::string& git, const std::string& at) {
        std::vector<std::pair<std::string, std::string>> out;
        Pipe ls(git + "-c core.quotepath=off ls-tree -r " + quote(at));
        for (std::string line; ls.line(line);) {
            std::size_t tab = line.find('\t'), id = line.rfind(' ', tab);
            if (line.compare(0, 3, "100") == 0) out.push_back({line.substr(tab + 1), line.substr(id + 1, 40)});
        }
        ls.close();
        return out;
    }

    // Asks git about many objects with one process. fn gets each answer line.
    template <class Fn>
    void ask(const std::string& git, const char* how, const std::vector<std::string>& names, Fn fn) {
        fs::path wanted = cache_ / "wanted.txt";
        std::ofstream list(wanted, std::ios::binary);
        for (const auto& n : names) list << n << "\n";
        list.close();
        Pipe p(git + "cat-file " + how + " < " + quote(wanted.string()));
        std::string line;
        for (std::size_t i = 0; i < names.size(); ++i) {
            p.line(line);
            fn(i, line, p);
        }
        p.close();
        fs::remove(wanted);
    }

    // What one part adds to a joined file.
    static std::string piece(const Join& j, Join::Kind kind, const std::string& text) {
        std::string out;
        bool within = false;
        for (std::size_t at = 0; at < text.size();) {
            std::size_t e = std::min(text.find('\n', at), text.size());
            std::string line = text.substr(at, e - at);
            at = e + 1;
            std::string bare = line;
            while (!bare.empty() && (bare.back() == '\r' || bare.back() == ' ')) bare.pop_back();
            if (j.drop.count(bare)) continue;
            if (!j.border.empty() && bare.find(j.border) != std::string::npos) {
                within = !within;
                continue;
            }
            if (kind != Join::part && kind != Join::maybe && within != (kind == Join::inside)) continue;
            if (kind == Join::inside && !j.erase.empty())
                for (std::size_t p; (p = line.find(j.erase)) != std::string::npos;) line.erase(p, j.erase.size());
            out += line + "\n";
        }
        return out;
    }

    void add_joined(const Join& j, const std::string& git,
                    const std::vector<std::pair<std::string, std::int32_t>>& commits,
                    const std::vector<std::pair<std::int32_t, std::string>>& tagged) {
        // Half a file is best looked at in the whole one.
        std::string shown = j.show;
        std::vector<std::string> parts;
        std::vector<bool> needed;
        for (auto& [kind, what] : j.pieces) {
            if (kind == Join::outside || kind == Join::inside) shown = what;
            if (kind != Join::line) parts.push_back(what), needed.push_back(kind != Join::maybe);
        }
        struct State {
            std::string rev, commit;
            std::int32_t day, release;
            std::vector<std::string> ids; // one for each part, "-" if it is not there
        };
        std::vector<State> states;
        for (auto& [commit, day] : commits) states.push_back({commit, commit.substr(0, 10), day, -1, {}});
        for (auto& [rel, rev] : tagged) states.push_back({rev, "", order_[rel], rel, {}});

        std::vector<std::string> names;
        for (const State& s : states)
            for (const auto& p : parts) names.push_back(s.rev + ":" + p);
        std::vector<std::string> blobs;
        std::map<std::string, std::string> texts;
        ask(git, "--batch-check", names, [&](std::size_t i, const std::string& line, Pipe&) {
            auto& ids = states[i / parts.size()].ids;
            if (line.find(" blob ") == std::string::npos) return ids.push_back("-");
            std::string id = line.substr(0, line.find(' '));
            ids.push_back(id);
            if (texts.try_emplace(id).second) blobs.push_back(id);
        });
        ask(git, "--batch", blobs, [&](std::size_t i, const std::string& line, Pipe& p) {
            texts[blobs[i]] = p.bytes(std::stoull(line.substr(line.rfind(' ') + 1)));
            p.bytes(1);
        });

        std::string last;
        std::vector<Loaded> batch;
        std::set<std::string> known;
        std::size_t held = 0;
        for (const State& s : states) {
            bool whole = true;
            for (std::size_t i = 0; i < parts.size(); ++i) whole = whole && (s.ids[i] != "-" || !needed[i]);
            if (!whole) continue;
            std::string key = "join " + j.path;
            for (const auto& id : s.ids) key += " " + id;
            if (known.insert(key).second) {
                std::string text;
                std::size_t n = 0;
                for (auto& [kind, what] : j.pieces)
                    if (kind == Join::line) text += what + "\n";
                    else if (const std::string& id = s.ids[n++]; id != "-") text += piece(j, kind, texts[id]);
                held += text.size();
                batch.push_back({key, fs::path(j.path).filename().string(), std::move(text), {}, {}});
                if (held > (64u << 20)) {
                    store(batch);
                    batch.clear();
                    held = 0;
                }
            }
            if (s.release >= 0 || key != last)
                events_[j.path].push_back({key, s.release >= 0 ? "" : last, s.commit, s.day, s.release, shown});
            if (s.release < 0) last = key;
        }
        store(batch);
    }

    // An old version whose download is gone is kept in a folder next to the recipes.
    static bool kept(const std::string& url) { return url.find("://") == std::string::npos; }

    void download(const std::string& url) const {
        if (kept(url)) return;
        fs::path dir = cache_ / slug(url);
        if (fs::exists(dir)) return;
        fs::path part = dir.string() + ".part";
        fs::remove_all(part);
        fs::create_directories(part);
        // A single source file is kept as it is, anything else gets unpacked.
        std::string name = url.substr(url.rfind('/') + 1);
        std::string ext = extension_of(name);
        bool plain = ext == ".h" || ext == ".hpp" || ext == ".c" || ext == ".cc" || ext == ".cpp";
        fs::path file = part / (plain ? "single/" + name : "archive");
        fs::create_directories(file.parent_path());
        ::run("curl -fsSL --retry 8 --retry-all-errors -o " + quote(file.string()) + " " + quote(url));
        if (!plain) {
            ::run("cmake -E chdir " + quote(part.string()) + " cmake -E tar xf archive");
            fs::remove(file);
        }
        fs::rename(part, dir);
    }

    void scan_archives() {
        std::ifstream in(recipes_ / "archives" / r_.archives);
        if (!in) throw std::runtime_error("cannot read archives/" + r_.archives);
        struct Row {
            std::string label, date, url;
        };
        std::vector<Row> rows;
        for (Row r; in >> r.label >> r.date >> r.url;) {
            if (r.url[0] != '=') {
                rows.push_back(r);
                continue;
            }
            // Nothing new since that release.
            const std::string like = r.url.substr(1);
            const std::size_t n = rows.size();
            for (std::size_t i = 0; i < n; ++i)
                if (rows[i].label == like) rows.push_back({r.label, r.date, rows[i].url});
            if (rows.size() == n) throw std::runtime_error(r_.archives + ": no release " + like + " before " + r.label);
        }

        // Some servers take seconds to answer, so ask for a few at a time.
        std::set<std::string> once;
        for (const Row& r : rows) once.insert(r.url);
        const std::vector<std::string> urls(once.begin(), once.end());
        std::atomic<std::size_t> next{0};
        std::vector<std::exception_ptr> failed(6);
        std::vector<std::thread> pool;
        for (auto& f : failed)
            pool.emplace_back([&] {
                try {
                    for (std::size_t i; (i = next++) < urls.size();) download(urls[i]);
                } catch (...) {
                    f = std::current_exception();
                }
            });
        for (auto& t : pool) t.join();
        for (auto& f : failed)
            if (f) std::rethrow_exception(f);

        std::map<std::string, std::string> last;
        for (const auto& [label, date, url] : rows) {
            fs::path dir = kept(url) ? recipes_ / url : cache_ / slug(url);
            const std::string home = kept(url) ? "https://github.com/Revengesuzuki/rsCopied/blob/main/data/" + url : url;
            std::int32_t day = parse_day(date), rel = -1;
            for (std::size_t i = 0; i < lib_.releases.size(); ++i)
                if (lib_.releases[i].label == label) rel = static_cast<std::int32_t>(i);
            if (rel < 0 && label != "-") rel = add_release(home, label, day);
            // Most archives hold one folder with everything in it.
            fs::directory_iterator top(dir), none;
            fs::path in_it = top != none && top->is_directory() ? top->path() : dir;
            if (kept(url) || (top != none && ++top != none)) in_it = dir;
            // In the same order on every machine.
            std::vector<std::string> paths;
            for (const auto& e : fs::recursive_directory_iterator(in_it))
                if (e.is_regular_file()) paths.push_back(e.path().lexically_relative(in_it).generic_string());
            std::sort(paths.begin(), paths.end());
            for (std::string& path : paths) {
                const fs::path at = in_it / path;
                std::smatch in_url;
                if (r_.url_path && std::regex_search(url, in_url, *r_.url_path)) path = in_url[1];
                if (!wanted(path)) continue;
                std::string key = "archive " + url + " " + path;
                store(key, at.filename().string(), read_file(at));
                if (borrowed(path)) {
                    const auto& units = contents_.at(key).units;
                    borrowed_.insert(units.begin(), units.end());
                    continue;
                }
                for (const auto& [re, to] : r_.archive_maps) path = std::regex_replace(path, re, to);
                path = usual_path(path);
                // Git may have the release, but only this download has the file.
                bool link = fs::exists(dir / "single") || rel < 0 || lib_.releases[rel].tag != home;
                std::string page = kept(url) ? home + "/" + at.lexically_relative(dir).generic_string() : link ? home : "";
                events_[path].push_back({key, last[path], "", day, rel, page});
                last[path] = key;
            }
        }
    }

    struct Loaded {
        std::string key, name, text;
        Source source;
        std::string stated;
    };

    void store(const std::string& key, const std::string& name, const std::string& text) {
        std::vector<Loaded> one;
        one.push_back({key, name, text, {}, {}});
        store(one);
    }

    // Splitting is most of the work, so it runs on every core. Unit ids are given
    // out afterwards, in order, to keep the data the same on every machine.
    void store(std::vector<Loaded>& batch) {
        std::atomic<std::size_t> next{0};
        auto work = [&] {
            for (std::size_t i; (i = next++) < batch.size();) {
                batch[i].source = split_units(batch[i].text);
                batch[i].stated = stated_version(r_.rules, batch[i].name, batch[i].text);
            }
        };
        std::vector<std::thread> pool;
        std::size_t cores = std::max(1u, std::thread::hardware_concurrency());
        for (std::size_t i = 1; i < std::min(cores, batch.size()); ++i) pool.emplace_back(work);
        work();
        for (auto& t : pool) t.join();
        for (Loaded& l : batch) {
            Content c;
            c.code = l.source.code;
            c.text = l.source.text;
            c.stated = std::move(l.stated);
            c.units.reserve(l.source.units.size());
            for (const Unit& u : l.source.units) {
                auto [it, fresh] = unit_ids_.try_emplace(u.hash, static_cast<std::uint32_t>(lib_.units.size()));
                if (fresh) lib_.units.push_back(u.hash);
                c.units.push_back(it->second);
            }
            contents_[l.key] = std::move(c);
        }
    }

    void sort_releases() {
        std::vector<std::uint32_t> by(lib_.releases.size());
        for (std::uint32_t i = 0; i < by.size(); ++i) by[i] = i;
        std::stable_sort(by.begin(), by.end(), [&](auto a, auto b) {
            if (order_[a] != order_[b]) return order_[a] < order_[b];
            return natural_less(lib_.releases[a].label, lib_.releases[b].label);
        });
        place_.resize(by.size());
        std::vector<Release> sorted;
        for (std::uint32_t i = 0; i < by.size(); ++i) {
            place_[by[i]] = i;
            sorted.push_back(lib_.releases[by[i]]);
        }
        lib_.releases = std::move(sorted);
    }

    void add_file(const std::string& path, std::vector<Event>& events) {
        std::stable_sort(events.begin(), events.end(), [](const Event& a, const Event& b) { return a.day < b.day; });
        UpstreamFile f;
        f.path = path;
        f.built = r_.built && std::regex_search(path, *r_.built);
        f.theirs = r_.theirs && std::regex_search(path, *r_.theirs);
        std::unordered_map<std::uint64_t, std::uint32_t> by_code;
        std::vector<const std::vector<std::uint32_t>*> seqs;
        std::map<std::uint32_t, std::pair<std::uint32_t, std::uint32_t>> at_release; // version, path
        std::string highest;
        std::uint32_t highest_at = 0;
        for (const Event& e : events) {
            const Content& c = contents_.at(e.key);
            if (c.units.empty()) continue;
            auto [it, fresh] = by_code.try_emplace(c.code, static_cast<std::uint32_t>(f.versions.size()));
            if (fresh) {
                Version v;
                v.code = c.code;
                v.size = static_cast<std::uint32_t>(c.units.size());
                v.commit = e.commit;
                v.day = e.day;
                v.stated = string_id(c.stated);
                v.path = string_id(e.path == path ? "" : e.path);
                static const std::vector<std::uint32_t> none;
                v.base = static_cast<std::int32_t>(f.versions.size()) - 1;
                if (auto b = contents_.find(e.before); b != contents_.end())
                    if (auto k = by_code.find(b->second.code); k != by_code.end() && k != it)
                        v.base = static_cast<std::int32_t>(k->second);
                v.edits = lib_.bytes.size();
                lib_.bytes += encode_edits(diff_ids(v.base >= 0 ? *seqs[v.base] : none, c.units), c.units);
                f.versions.push_back(std::move(v));
                seqs.push_back(&c.units);
                ++versions_;
            }
            if (!c.stated.empty() && c.stated[0] >= '0' && c.stated[0] <= '9' && natural_less(highest, c.stated)) {
                highest = c.stated;
                highest_at = it->second;
            }
            Version& v = f.versions[it->second];
            if (v.commit.empty() && v.day == e.day) v.commit = e.commit;
            auto text = static_cast<std::uint32_t>(c.text);
            if (std::find(v.texts.begin(), v.texts.end(), text) == v.texts.end()) v.texts.push_back(text);
            if (e.release >= 0) at_release[place_[e.release]] = {it->second, string_id(e.path == path ? "" : e.path)};
        }
        // The last version may have raised a number in a comment and nothing else.
        if (!highest.empty()) f.versions[highest_at].stated = string_id(highest);
        for (auto& [rel, what] : at_release) {
            auto [ver, where] = what;
            if (!f.runs.empty() && f.runs.back().version == ver && f.runs.back().path == where &&
                f.runs.back().first + f.runs.back().count == rel)
                ++f.runs.back().count;
            else
                f.runs.push_back({rel, 1, ver, where});
        }
        if (!f.versions.empty()) lib_.files.push_back(std::move(f));
    }

    std::uint32_t string_id(const std::string& s) {
        auto [it, fresh] = strings_.try_emplace(s, static_cast<std::uint32_t>(lib_.strings.size()));
        if (fresh) lib_.strings.push_back(s);
        return it->second;
    }

    static std::vector<Hunk> diff_ids(const std::vector<std::uint32_t>& a, const std::vector<std::uint32_t>& b) {
        std::vector<std::uint64_t> x(a.begin(), a.end()), y(b.begin(), b.end());
        return diff(x, y);
    }

    const Recipe& r_;
    fs::path cache_, recipes_;
    Library lib_;
    std::unordered_map<std::uint64_t, std::uint32_t> unit_ids_;
    std::unordered_map<std::string, std::uint32_t> strings_;
    std::unordered_map<std::string, Content> contents_;
    std::set<std::uint32_t> borrowed_;
    std::map<std::string, std::vector<Event>> events_;
    std::vector<std::int32_t> order_;       // commit day of each release as added
    std::vector<std::uint32_t> place_;      // release as added -> sorted place
    std::size_t versions_ = 0;
};

int usage() {
    std::cerr << "usage: rscopied-build --recipes FILE --cache DIR --out FILE [--only NAME]...\n";
    return 2;
}

} // namespace

int main(int argc, char** argv) try {
    fs::path recipes, cache, out;
    std::set<std::string> only;
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        if (i + 1 >= argc) return usage();
        std::string v = argv[++i];
        if (a == "--recipes") recipes = v;
        else if (a == "--cache") cache = v;
        else if (a == "--out") out = v;
        else if (a == "--only") only.insert(v);
        else return usage();
    }
    if (recipes.empty() || cache.empty() || out.empty()) return usage();
#ifdef _WIN32
    // cmd.exe would take a git.exe from the current folder before the one in PATH.
    _putenv_s("NoDefaultCurrentDirectoryInExePath", "1");
#endif
    const std::vector<Recipe> all = read_recipes(recipes);
    for (const std::string& name : only)
        if (std::none_of(all.begin(), all.end(), [&](const Recipe& r) { return r.name == name; }))
            throw std::runtime_error("no library called " + name + " in " + recipes.string());
    fs::create_directories(cache);
    Data d;
    d.day = static_cast<std::int32_t>(
        std::chrono::floor<std::chrono::days>(std::chrono::system_clock::now()).time_since_epoch().count());
    for (const Recipe& r : all) {
        if (!only.empty() && !only.count(r.name)) continue;
        d.libraries.push_back(Builder(r, cache, recipes.parent_path()).run());
    }
    std::string bytes = write_data(d);
    read_data(bytes); // never leave a file we could not read back
    std::ofstream f(out, std::ios::binary);
    f << bytes;
    if (!f.flush()) throw std::runtime_error("cannot write " + out.string());
    std::cerr << out.string() << ": " << d.libraries.size() << " libraries, " << bytes.size() / 1024 << " KiB\n";
} catch (const std::exception& e) {
    std::cerr << "rscopied-build: " << e.what() << "\n";
    return 2;
}

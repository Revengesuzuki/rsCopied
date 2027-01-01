// SPDX-License-Identifier: GPL-3.0-or-later
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

#include "accept.hpp"
#include "carry.hpp"
#include "learn.hpp"
#include "report.hpp"

#ifdef _WIN32
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#elif defined(__APPLE__)
#include <mach-o/dyld.h>
#endif

namespace fs = std::filesystem;

namespace {

constexpr const char* kHelp =
    "usage: rscopied [options] [folder]\n"
    "       rscopied --old DIR --new DIR --out DIR [folder]\n"
    "       rscopied --learn NAME --out FILE DIR...\n"
    "\n"
    "Finds libraries pasted into a C or C++ project, names their version and\n"
    "lists what was changed in them.\n"
    "\n"
    "  --data FILE   the library data (default: rscopied.dat next to the program)\n"
    "  --also FILE   data made with --learn, on top of that; may be given more than once\n"
    "  --json        print JSON\n"
    "  --all         list unchanged files, every edit, and files that only hold\n"
    "                some library code\n"
    "  --accept      write the changed files to rscopied.accept in the folder;\n"
    "                they are not reported again until they are edited again\n"
    "  --github      print marks and a summary for GitHub Actions\n"
    "  --list        print the libraries it knows\n"
    "  --version     print the version\n"
    "\n"
    "To take the edits in a copy along to a later release, unpack the release it comes\n"
    "from and the one to go to:\n"
    "\n"
    "  --old DIR     the release the copy comes from\n"
    "  --new DIR     the release to go to\n"
    "  --out DIR     a new folder for the result; nothing is written anywhere else\n"
    "\n"
    "To look for a library that rscopied does not know, unpack its releases, each into\n"
    "a folder with the version in its name:\n"
    "\n"
    "  --learn NAME  make data for the library NAME from the folders\n"
    "  --out FILE    the new data file, for --also; it holds hashes and no source text\n"
    "\n"
    "Exit code: 0 no changed copy (or all accepted), 1 a copy was changed,\n"
    "2 something could not be checked. With --out: 0 all edits carried over, 1 there\n"
    "are conflicts or files left to do by hand, 2 nothing was written or something\n"
    "could not be checked.\n";

// The system says where the program is. Its first argument does not if it was found
// through PATH, and data from the current folder may be anybody's.
fs::path beside_program(const char* argv0) {
    std::error_code ec;
    fs::path self;
#ifdef _WIN32
    std::wstring name(32768, L'\0');
    name.resize(GetModuleFileNameW(nullptr, name.data(), static_cast<DWORD>(name.size())));
    self = name;
#elif defined(__APPLE__)
    std::uint32_t size = 0;
    _NSGetExecutablePath(nullptr, &size);
    std::string name(size, '\0');
    if (_NSGetExecutablePath(name.data(), &size) == 0) self = fs::canonical(name.c_str(), ec);
#elif defined(__linux__)
    self = fs::read_symlink("/proc/self/exe", ec);
#endif
    if (ec || self.empty()) self = fs::weakly_canonical(argv0, ec);
    return self.parent_path() / "rscopied.dat";
}

rsc::Data load(const fs::path& file) {
    std::ifstream f(file, std::ios::binary | std::ios::ate);
    if (!f) throw std::runtime_error("no library data at " + file.string());
    if (!fs::is_regular_file(file)) throw std::runtime_error("cannot read " + file.string());
    std::string bytes(static_cast<std::size_t>(f.tellg()), '\0');
    f.seekg(0);
    if (!f.read(bytes.data(), static_cast<std::streamsize>(bytes.size())))
        throw std::runtime_error("cannot read " + file.string());
    return rsc::read_data(std::move(bytes));
}

} // namespace

int main(int argc, char** argv) try {
    fs::path root = ".", data = beside_program(argv[0]);
    bool as_json = false, all = false, github = false, accept = false, list = false;
    rsc::Carry carry;
    rsc::Learn learn;
    bool learning = false;
    std::vector<fs::path> also;
    const std::set<std::string> with_value{"--data", "--also", "--old", "--new", "--out", "--learn"};
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        if (a == "--help" || a == "-h") {
            std::cout << kHelp;
            return 0;
        }
        if (a == "--version") {
            std::cout << "rscopied " RSCOPIED_VERSION "\n";
            return 0;
        }
        if (i + 1 == argc && with_value.count(a)) throw std::runtime_error(a + " needs a value");
        if (a == "--json") as_json = true;
        else if (a == "--all") all = true;
        else if (a == "--github") github = true;
        else if (a == "--accept") accept = true;
        else if (a == "--list") list = true;
        else if (a == "--data" && i + 1 < argc) data = argv[++i];
        else if (a == "--old" && i + 1 < argc) carry.from = argv[++i];
        else if (a == "--new" && i + 1 < argc) carry.to = argv[++i];
        else if (a == "--out" && i + 1 < argc) carry.out = argv[++i];
        else if (a == "--also" && i + 1 < argc) also.push_back(argv[++i]);
        else if (a == "--learn" && i + 1 < argc) learn.name = argv[++i], learning = true;
        else if (a.size() > 1 && a[0] == '-') throw std::runtime_error("unknown option " + a);
        else learn.releases.push_back(a);
    }
    if (learning) {
        if (as_json || all || github || accept || list || !carry.from.empty() || !carry.to.empty())
            throw std::runtime_error("--learn goes with --out, --data and --also only");
        if (carry.out.empty() || learn.releases.empty()) throw std::runtime_error("--learn needs --out and at least one folder");
        std::swap(learn.out, carry.out);
    } else if (!learn.releases.empty()) {
        if (learn.releases.size() > 1) throw std::runtime_error("give one folder");
        root = learn.releases[0];
    }
    if (as_json + github + accept + list > 1)
        throw std::runtime_error("use only one of --json, --github, --accept and --list");
    const bool carrying = !carry.from.empty() || !carry.to.empty() || !carry.out.empty();
    if (carrying && (carry.from.empty() || carry.to.empty() || carry.out.empty()))
        throw std::runtime_error("--old, --new and --out belong together");
    if (carrying && (as_json || github || accept || list))
        throw std::runtime_error("--out does not go with --json, --github, --accept and --list");
    rsc::Data d = load(data);
    for (const fs::path& p : also) rsc::add_own(d, load(p), p.string());
    if (list) {
        rsc::print_libraries(std::cout, d);
        return 0;
    }
    rsc::Matcher matcher(d);
    if (learning) {
        rsc::learn(std::cout, d, matcher, learn);
        return 0;
    }
    if (carrying) {
        carry.project = root;
        carry.all = all;
        const int code = rsc::carry_over(std::cout, matcher, carry);
        std::cout.flush();
        if (!std::cout) throw std::runtime_error("cannot write the report");
        return code;
    }
    rsc::Scan s = matcher.scan(root);
    const fs::path accept_file = root / rsc::kAcceptFile;
    if (accept) {
        if (!s.unread.empty()) {
            for (const std::string& u : s.unread) std::cerr << "not checked: " << rsc::shown(u) << "\n";
            throw std::runtime_error("nothing accepted, because some files could not be checked");
        }
        std::size_t n = rsc::write_accept_file(accept_file, s);
        std::cout << accept_file.string() << ": " << n << (n == 1 ? " changed file" : " changed files") << " accepted\n";
        return 0;
    }
    rsc::Accepted known = rsc::apply_accept_file(accept_file, s);
    if (as_json) {
        rsc::print_json(std::cout, d, s);
    } else if (github) {
        std::string prefix;
        if (const char* w = std::getenv("GITHUB_WORKSPACE")) {
            fs::path rel = fs::weakly_canonical(root).lexically_relative(fs::weakly_canonical(w));
            if (!rel.empty() && rel != "." && *rel.begin() != "..") prefix = rel.generic_string() + "/";
        }
        const char* page = std::getenv("GITHUB_STEP_SUMMARY");
        std::ofstream summary;
        if (page) summary.open(page, std::ios::binary | std::ios::app);
        rsc::print_github(std::cout, summary, d, s, root, prefix);
    } else {
        rsc::print_text(std::cout, d, s, root, all);
    }
    std::cout.flush();
    if (!std::cout) throw std::runtime_error("cannot write the report");
    for (const std::string& p : known.outdated)
        std::cerr << "rscopied: " << rsc::kAcceptFile << " no longer covers " << rsc::shown(p) << "\n";
    rsc::Totals t = rsc::count(s);
    return t.changed ? 1 : t.unread ? 2 : 0;
} catch (const std::exception& e) {
    std::cerr << "rscopied: " << rsc::shown(e.what()) << "\n";
    return 2;
}

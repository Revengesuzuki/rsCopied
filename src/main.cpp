// SPDX-License-Identifier: GPL-3.0-or-later
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <string>

#include "report.hpp"

namespace fs = std::filesystem;

namespace {

constexpr const char* kHelp =
    "usage: rscopied [options] [folder]\n"
    "\n"
    "Finds libraries pasted into a C or C++ project, names their version and\n"
    "lists what was changed in them.\n"
    "\n"
    "  --data FILE   the library data (default: rscopied.dat next to the program)\n"
    "  --json        print JSON\n"
    "  --all         list unchanged files, every edit, and files that only hold\n"
    "                some library code\n"
    "  --version     print the version\n"
    "\n"
    "Exit code: 0 no changed copy, 1 a copy was changed, 2 something could not\n"
    "be checked.\n";

fs::path beside_program(const char* argv0) {
    std::error_code ec;
#ifdef __linux__
    fs::path self = fs::read_symlink("/proc/self/exe", ec);
    if (!ec) return self.parent_path() / "rscopied.dat";
#endif
    fs::path p = fs::weakly_canonical(argv0, ec);
    return p.parent_path() / "rscopied.dat";
}

} // namespace

int main(int argc, char** argv) try {
    fs::path root = ".", data = beside_program(argv[0]);
    bool as_json = false, all = false, have_root = false;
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
        if (a == "--json") as_json = true;
        else if (a == "--all") all = true;
        else if (a == "--data" && i + 1 < argc) data = argv[++i];
        else if (a.size() > 1 && a[0] == '-') throw std::runtime_error("unknown option " + a);
        else if (have_root) throw std::runtime_error("give one folder");
        else root = a, have_root = true;
    }
    std::ifstream f(data, std::ios::binary);
    if (!f) throw std::runtime_error("no library data at " + data.string());
    rsc::Data d = rsc::read_data({std::istreambuf_iterator<char>(f), {}});
    rsc::Matcher matcher(d);
    rsc::Scan s = matcher.scan(root);
    if (as_json) rsc::print_json(std::cout, d, s);
    else rsc::print_text(std::cout, d, s, root, all);
    std::cout.flush();
    if (!std::cout) throw std::runtime_error("cannot write the report");
    rsc::Totals t = rsc::count(s);
    return t.changed ? 1 : t.unread ? 2 : 0;
} catch (const std::exception& e) {
    std::cerr << "rscopied: " << e.what() << "\n";
    return 2;
}

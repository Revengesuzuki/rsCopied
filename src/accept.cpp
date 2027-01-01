// SPDX-License-Identifier: GPL-3.0-or-later
#include "accept.hpp"

#include <cstdio>
#include <fstream>
#include <map>
#include <stdexcept>

namespace rsc {
namespace {

struct Line {
    std::string text, path;   // path is empty for notes and blank lines
    std::uint64_t code = 0;
};

std::vector<Line> read_lines(const std::filesystem::path& file) {
    std::vector<Line> out;
    std::error_code ec;
    if (!std::filesystem::exists(file, ec)) {
        if (ec) throw std::runtime_error("cannot open " + file.string() + ": " + ec.message());
        return out;
    }
    if (!std::filesystem::is_regular_file(file, ec)) throw std::runtime_error(file.string() + " is not a file");
    std::ifstream in(file, std::ios::binary);
    if (!in) throw std::runtime_error("cannot read " + file.string());
    int no = 0;
    for (std::string s; std::getline(in, s);) {
        ++no;
        if (no == 1 && s.compare(0, 3, "\xef\xbb\xbf") == 0) s.erase(0, 3);  // some editors on Windows
        if (!s.empty() && s.back() == '\r') s.pop_back();
        Line l;
        l.text = s;
        std::size_t b = s.find_first_not_of(" \t");
        if (b != std::string::npos && s[b] != '#') {
            std::size_t e = s.find_first_of(" \t", b);
            std::size_t p = e == std::string::npos ? e : s.find_first_not_of(" \t", e);
            bool good = p != std::string::npos && e - b == 16 &&
                        s.find_first_not_of("0123456789abcdef", b) >= e;
            if (!good)
                throw std::runtime_error(file.string() + ":" + std::to_string(no) + ": expected a hash and a path");
            l.code = std::stoull(s.substr(b, 16), nullptr, 16);
            l.path = s.substr(p, s.find_last_not_of(" \t") + 1 - p);
        }
        out.push_back(std::move(l));
    }
    if (in.bad()) throw std::runtime_error("cannot read " + file.string());
    return out;
}

std::string entry(std::uint64_t code, const std::string& path) {
    char b[17];
    std::snprintf(b, sizeof b, "%016llx", static_cast<unsigned long long>(code));
    return std::string(b) + " " + path;
}

// The scanned folder may come from anybody, so a link in place of the list must not
// decide which file is written. The list stays whole if the disk is full.
void replace_file(const std::filesystem::path& file, const std::string& text) {
    namespace fs = std::filesystem;
    std::error_code ec;
    const fs::file_status old = fs::symlink_status(file, ec);
    if (fs::exists(old)) {
        if (!fs::is_regular_file(old)) throw std::runtime_error(file.string() + " is a link or no file, so it is not written");
        if (!std::ofstream(file, std::ios::binary | std::ios::app)) throw std::runtime_error("cannot write " + file.string());
    }
    fs::path fresh = file;
    fresh += ".new";
    if (fs::exists(fs::symlink_status(fresh, ec))) throw std::runtime_error(fresh.string() + " is in the way");
    std::ofstream f(fresh, std::ios::binary);
    if (!f) throw std::runtime_error("cannot write " + fresh.string());
    f << text;
    f.close();
    if (f) {
        if (fs::exists(old)) fs::permissions(fresh, old.permissions(), ec);
        fs::rename(fresh, file, ec);
        if (!ec) return;
    }
    fs::remove(fresh, ec);
    throw std::runtime_error("cannot write " + file.string());
}

} // namespace

Accepted apply_accept_file(const std::filesystem::path& file, Scan& scan) {
    std::map<std::string, FileMatch*> changed;
    for (Copy& c : scan.copies)
        for (FileMatch& m : c.files)
            if (m.state == State::changed) changed[m.path] = &m;
    Accepted a;
    for (const Line& l : read_lines(file)) {
        if (l.path.empty()) continue;
        auto it = changed.find(l.path);
        if (it != changed.end() && it->second->code == l.code) {
            a.files += !it->second->accepted;
            it->second->accepted = true;
        } else {
            a.outdated.push_back(l.path);
        }
    }
    return a;
}

std::size_t write_accept_file(const std::filesystem::path& file, const Scan& scan) {
    std::map<std::string, std::uint64_t> changed;
    for (const Copy& c : scan.copies)
        for (const FileMatch& m : c.files)
            if (m.state == State::changed) {
                if (m.path.find_first_of("\r\n") != std::string::npos)
                    throw std::runtime_error("a file name with a line break cannot be accepted");
                if (m.path.front() == ' ' || m.path.front() == '\t' || m.path.back() == ' ' || m.path.back() == '\t')
                    throw std::runtime_error("a path that starts or ends with a blank cannot be accepted");
                changed[m.path] = m.code;
            }
    const std::size_t n = changed.size();
    std::vector<Line> lines = read_lines(file);
    std::string out;
    if (lines.empty())
        out = "# Edits to pasted libraries that rscopied should not report.\n"
              "# An entry stops working when the file is edited again.\n";
    for (const Line& l : lines) {
        if (l.path.empty()) {
            out += l.text + "\n";
        } else if (auto it = changed.find(l.path); it != changed.end()) {
            out += entry(it->second, l.path) + "\n";
            changed.erase(it);
        }
    }
    for (auto& [path, code] : changed) out += entry(code, path) + "\n";
    replace_file(file, out);
    return n;
}

} // namespace rsc

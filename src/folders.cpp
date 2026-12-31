// SPDX-License-Identifier: GPL-3.0-or-later
#include "folders.hpp"

#include <fstream>
#include <iterator>
#include <stdexcept>

namespace fs = std::filesystem;

namespace rsc {
namespace {

constexpr std::uintmax_t kBiggest = 128u << 20;

} // namespace

std::string base_name(const std::string& path) { return path.substr(path.rfind('/') + 1); }

void fail(const std::string& why) { throw std::runtime_error(why); }

std::string plural(std::size_t n, const std::string& one, const std::string& many) {
    return std::to_string(n) + " " + (n == 1 ? one : many.empty() ? one + "s" : many);
}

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

fs::path place_for(const fs::path& out, const std::vector<fs::path>& read_only) {
    fs::path name = out;
    if (!name.has_filename()) name = name.parent_path();
    std::error_code ec;
    const fs::path parent = fs::canonical(name.has_parent_path() ? name.parent_path() : fs::path("."), ec);
    if (ec || !fs::is_directory(parent, ec)) fail("the folder for " + out.string() + " is not there");
    if (name.filename().empty() || name.filename() == "." || name.filename() == "..") fail(out.string() + " is no name for something new");
    for (fs::path up = parent;; up = up.parent_path()) {
        for (const fs::path& r : read_only)
            if (fs::equivalent(up, r, ec)) fail(out.string() + " is inside " + r.string() + ", where nothing is written");
        if (up == up.parent_path()) break;
    }
    return parent / name.filename();
}

} // namespace rsc

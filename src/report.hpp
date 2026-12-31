// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <filesystem>
#include <ostream>

#include "match.hpp"

namespace rsc {

struct Totals {
    std::size_t copies = 0, files = 0, changed = 0, accepted = 0, older = 0, newer = 0, unread = 0;
};

Totals count(const Scan& s);
// File names and code can hold anything. This is one line of UTF-8 without terminal codes.
std::string shown(std::string_view s);
void print_text(std::ostream& o, const Data& d, const Scan& s, const std::filesystem::path& root, bool all);
// For GitHub Actions: the text report, a mark on every changed file and a table
// for the summary page. prefix is the scanned folder inside the repository.
void print_github(std::ostream& o, std::ostream& summary, const Data& d, const Scan& s,
                  const std::filesystem::path& root, const std::string& prefix);
void print_libraries(std::ostream& o, const Data& d);
void print_json(std::ostream& o, const Data& d, const Scan& s);

} // namespace rsc

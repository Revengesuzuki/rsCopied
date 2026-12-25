// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <filesystem>
#include <string>
#include <vector>

#include "match.hpp"

namespace rsc {

// The edits a project wants to keep. A text file with "code-hash path" lines;
// anything after '#' at the start of a line is the project's own note.
// An entry covers the file as it is now, so the next edit is reported again.
inline constexpr const char* kAcceptFile = "rscopied.accept";

struct Accepted {
    std::size_t files = 0;                 // changed files covered
    std::vector<std::string> outdated;     // entries that cover nothing any more
};

// Marks the covered files in the scan. Throws if a line makes no sense.
Accepted apply_accept_file(const std::filesystem::path& file, Scan& scan);

// Adds or updates a line for every changed file and drops outdated ones.
// Notes stay where they are. Returns the number of changed files.
std::size_t write_accept_file(const std::filesystem::path& file, const Scan& scan);

} // namespace rsc

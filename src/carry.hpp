// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <filesystem>
#include <ostream>

#include "match.hpp"

namespace rsc {

struct Carry {
    std::filesystem::path project;    // folder with one copy of the library in it, only read
    std::filesystem::path from;       // the unpacked release the copy was made from, only read
    std::filesystem::path to;         // the one to go to, only read
    std::filesystem::path out;        // must not be there yet
    bool all = false;                 // print long lists in full
};

// Writes the files of the copy as they are in the release to go to, with the project's
// edits in them. Returns the exit code, throws std::runtime_error if nothing was written.
int carry_over(std::ostream& o, const Matcher& matcher, const Carry& what);

} // namespace rsc

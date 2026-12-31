// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <filesystem>
#include <ostream>
#include <string>
#include <vector>

#include "match.hpp"

namespace rsc {

struct Learn {
    std::string name;                              // of the library
    std::vector<std::filesystem::path> releases;   // unpacked, only read
    std::filesystem::path out;                     // the data file, must not be there yet
};

// Makes library data from releases the user has, for libraries that the data does not
// have. What a release holds unchanged from a known library is left out.
void learn(std::ostream& o, const Data& known, const Matcher& matcher, const Learn& what);

// Adds the libraries of such a file to the data.
void add_own(Data& to, Data own, const std::string& from);

} // namespace rsc

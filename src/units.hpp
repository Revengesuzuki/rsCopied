// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace rsc {

// A piece of code ending at ';', '{', '}', a long comma list, or a whole
// preprocessor directive. Comments and layout are not part of it, so running a
// formatter over a file leaves its units alone.
struct Unit {
    std::uint64_t hash = 0;
    std::uint32_t line = 0;     // first line, 1-based
    std::uint32_t last = 0;     // last line
    std::uint32_t size = 0;     // characters kept
    bool include = false;       // an #include directive
    bool words = false;         // has a name or a string in it, not only numbers
};

struct Source {
    std::vector<Unit> units;
    std::uint64_t code = 0;     // all units in order
    std::uint64_t text = 0;     // every non-blank byte, comments included
};

// Units are stored in the data file with this many bytes.
inline constexpr int kUnitBytes = 6;
inline constexpr int kUnitBits = kUnitBytes * 8;

std::uint64_t hash_bytes(std::string_view s);
Source split_units(std::string_view text);

// Whether all lines end with a carriage return only, as they did before Mac OS X.
bool old_mac(std::string_view text);

} // namespace rsc

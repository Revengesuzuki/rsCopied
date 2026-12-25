// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <filesystem>
#include <ostream>

#include "match.hpp"

namespace rsc {

struct Totals {
    std::size_t copies = 0, files = 0, changed = 0, unreleased = 0, unread = 0;
};

Totals count(const Scan& s);
void print_text(std::ostream& o, const Data& d, const Scan& s, const std::filesystem::path& root, bool all);
void print_json(std::ostream& o, const Data& d, const Scan& s);

} // namespace rsc

// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <span>
#include <vector>

namespace rsc {

// a[a0, a1) was replaced by b[b0, b1).
struct Hunk {
    std::uint32_t a0, a1, b0, b1;
};

std::vector<Hunk> diff(std::span<const std::uint64_t> a, std::span<const std::uint64_t> b);

} // namespace rsc

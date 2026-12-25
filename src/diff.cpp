// SPDX-License-Identifier: GPL-3.0-or-later
#include "diff.hpp"

#include <algorithm>
#include <unordered_map>

namespace rsc {
namespace {

using Seq = std::span<const std::uint64_t>;

class Differ {
public:
    Differ(Seq a, Seq b) : a_(a), b_(b) {}

    std::vector<Hunk> run() {
        solve(0, u32(a_.size()), 0, u32(b_.size()));
        return std::move(out_);
    }

private:
    using u32 = std::uint32_t;

    void emit(u32 a0, u32 a1, u32 b0, u32 b1) {
        if (a0 == a1 && b0 == b1) return;
        if (!out_.empty() && out_.back().a1 == a0 && out_.back().b1 == b0) {
            out_.back().a1 = a1;
            out_.back().b1 = b1;
        } else {
            out_.push_back({a0, a1, b0, b1});
        }
    }

    void solve(u32 a0, u32 a1, u32 b0, u32 b1) {
        while (a0 < a1 && b0 < b1 && a_[a0] == b_[b0]) ++a0, ++b0;
        u32 tail = 0;
        while (a0 < a1 - tail && b0 < b1 - tail && a_[a1 - tail - 1] == b_[b1 - tail - 1]) ++tail;
        a1 -= tail;
        b1 -= tail;
        if (a0 == a1 || b0 == b1) return emit(a0, a1, b0, b1);
        if (std::uint64_t(a1 - a0) * (b1 - b0) <= 1u << 20) return table(a0, a1, b0, b1);

        // Too big for a table: cut at units that occur once on each side.
        std::vector<std::pair<u32, u32>> cuts = anchors(a0, a1, b0, b1);
        if (cuts.empty()) return emit(a0, a1, b0, b1);
        for (auto [i, j] : cuts) {
            solve(a0, i, b0, j);
            a0 = i + 1;
            b0 = j + 1;
        }
        solve(a0, a1, b0, b1);
    }

    std::vector<std::pair<u32, u32>> anchors(u32 a0, u32 a1, u32 b0, u32 b1) const {
        struct Seen {
            u32 na = 0, nb = 0, i = 0, j = 0;
        };
        std::unordered_map<std::uint64_t, Seen> seen;
        for (u32 i = a0; i < a1; ++i) {
            Seen& s = seen[a_[i]];
            ++s.na;
            s.i = i;
        }
        for (u32 j = b0; j < b1; ++j)
            if (auto it = seen.find(b_[j]); it != seen.end()) {
                ++it->second.nb;
                it->second.j = j;
            }
        std::vector<std::pair<u32, u32>> pairs;
        for (auto& [h, s] : seen)
            if (s.na == 1 && s.nb == 1) pairs.push_back({s.i, s.j});
        std::sort(pairs.begin(), pairs.end());

        // Longest run of pairs that keeps the order on both sides.
        std::vector<std::size_t> top, prev(pairs.size());
        for (std::size_t k = 0; k < pairs.size(); ++k) {
            auto it = std::lower_bound(top.begin(), top.end(), pairs[k].second,
                                       [&](std::size_t t, u32 v) { return pairs[t].second < v; });
            prev[k] = it == top.begin() ? SIZE_MAX : *(it - 1);
            if (it == top.end()) top.push_back(k);
            else *it = k;
        }
        std::vector<std::pair<u32, u32>> out;
        for (std::size_t k = top.empty() ? SIZE_MAX : top.back(); k != SIZE_MAX; k = prev[k])
            out.push_back(pairs[k]);
        std::reverse(out.begin(), out.end());
        return out;
    }

    void table(u32 a0, u32 a1, u32 b0, u32 b1) {
        const u32 n = a1 - a0, m = b1 - b0, w = m + 1;
        std::vector<u32> t(std::size_t(n + 1) * w);
        for (u32 i = n; i-- > 0;)
            for (u32 j = m; j-- > 0;)
                t[std::size_t(i) * w + j] =
                    a_[a0 + i] == b_[b0 + j]
                        ? t[std::size_t(i + 1) * w + j + 1] + 1
                        : std::max(t[std::size_t(i + 1) * w + j], t[std::size_t(i) * w + j + 1]);
        u32 i = 0, j = 0;
        while (i < n && j < m) {
            if (a_[a0 + i] == b_[b0 + j]) ++i, ++j;
            else if (t[std::size_t(i + 1) * w + j] >= t[std::size_t(i) * w + j + 1])
                emit(a0 + i, a0 + i + 1, b0 + j, b0 + j), ++i;
            else
                emit(a0 + i, a0 + i, b0 + j, b0 + j + 1), ++j;
        }
        emit(a0 + i, a1, b0 + j, b1);
    }

    Seq a_, b_;
    std::vector<Hunk> out_;
};

} // namespace

std::vector<Hunk> diff(Seq a, Seq b) { return Differ(a, b).run(); }

} // namespace rsc

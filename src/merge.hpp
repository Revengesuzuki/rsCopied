// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace rsc {

// One place where the project's file differs from the old release.
struct MergePart {
    enum Kind {
        carried,     // now in the result
        theirs_too,  // upstream made the same change
        conflict,    // upstream changed the same lines, so both are in the result between marks
    };
    Kind kind = carried;
    std::uint32_t line = 0;           // in the result; for a missing line the one that follows
    std::uint32_t mine = 0;           // the same in the project's file
    std::uint32_t added = 0;          // lines only the project has
    std::uint32_t removed = 0;        // lines only upstream has
    bool twice = false;               // carried, but the new release has these lines in another place
};

struct Merged {
    std::string text;
    std::vector<MergePart> parts;
    std::uint32_t layout = 0;         // lines that differ from the old release in blanks only
};

// Brings the edits between base and mine into theirs, by lines, as "git merge-file"
// does. Line ends are no edits. If all in mine are of one kind, the result has them too.
// In code, blanks are no edits either as long as they mean nothing. The result has
// upstream's.
Merged merge_lines(std::string_view base, std::string_view mine, std::string_view theirs,
             const std::string& mine_name, const std::string& theirs_name, bool code = false);

// theirs with the line ends of mine.
std::string with_line_ends(std::string_view theirs, std::string_view mine);

} // namespace rsc

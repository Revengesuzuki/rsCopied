// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <filesystem>
#include <memory>
#include <string>
#include <vector>

#include "data.hpp"

namespace rsc {

enum class State {
    same,      // the upstream file, blank space aside
    layout,    // same code, other comments
    changed,   // upstream code with edits no upstream version has
    generated, // made by upstream's build, from an .in file or by a generator
    older,     // states a version from before the first one known, so edits cannot be told
    newer,     // the same for a version after the last one known
    part,      // holds or grew out of upstream code, too far apart to list edits
};

struct Edit {
    std::uint32_t line = 0, last = 0; // in the project's file; where it is missing if nothing was added
    std::uint32_t added = 0;          // units only the project has
    std::uint32_t removed = 0;        // units only upstream has
    bool include_only = false;
    bool later_upstream = false;      // a later upstream version of the file has all added units
};

struct FileMatch {
    std::string path;                 // in the project
    std::uint32_t file = 0;           // Library::files
    std::uint32_t version = 0;        // UpstreamFile::versions
    State state = State::same;
    std::vector<Edit> edits;
    std::uint32_t shared = 0, units = 0;
    std::string stated;               // version the project's file states
    std::string bound;                // if older or newer: the first or last version known to be stated
    float first = 0, last = 0;        // share of units it has in common with the first and last known version
    std::uint64_t code = 0;           // Source::code
    bool accepted = false;            // changed, but listed in the accept file
    bool faint = false;               // not the same, and has little in common that says where it is from
};

// One copy of one library.
struct Copy {
    const Library* library = nullptr;
    std::string root;                 // project folder, "." for the top
    std::vector<FileMatch> files;
    std::vector<std::uint32_t> releases; // fit equally well, oldest first
    std::int32_t snapshot = 0;        // if set, unreleased code of this day or later
    std::string commit;               // the newest commit in a snapshot
    std::string stated;               // version a snapshot states
    State known = State::same;        // older or newer if most of its files are
    std::string bound;                // the first or last known release then
    std::uint32_t edge = UINT32_MAX;  // the same in Library::releases, if it is one
};

struct Scan {
    std::vector<Copy> copies;
    std::vector<std::string> unread;  // could not be checked, with the reason
    std::size_t files = 0;            // C and C++ files looked at
};

// By its name, a C or C++ file.
bool is_code(const std::filesystem::path& p);

class Matcher {
public:
    explicit Matcher(const Data& d);
    ~Matcher();
    Scan scan(const std::filesystem::path& root) const;

private:
    struct Index;
    std::unique_ptr<Index> index_;
    const Data& data_;
};

} // namespace rsc

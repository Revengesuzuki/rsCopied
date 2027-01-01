// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "diff.hpp"

namespace rsc {

// Where a file states its own version.
struct VersionRule {
    std::string file;                 // file name, or "*"
    std::string after;                // text right before the version, or
    std::vector<std::string> macros;  // macros whose values are joined by dots; with
                                      // "after" the version of every file with that text
};

std::string stated_version(const VersionRule& rule, std::string_view file, std::string_view text);
std::string stated_version(const std::vector<VersionRule>& rules, std::string_view file,
                           std::string_view text);

struct Release {
    std::string tag;
    std::string label;
    std::int32_t day = 0;             // days since 1970, 0 if not trusted
};

// One distinct code content of an upstream file.
struct Version {
    std::int32_t base = -1;           // stored as edits to this version
    std::uint32_t size = 0;           // units
    std::uint64_t code = 0;
    std::vector<std::uint32_t> texts; // seen with these comments (short hashes)
    std::string commit;               // first commit with it, empty for archives
    std::int32_t day = 0;
    std::uint32_t stated = 0;         // index into Library::strings
    std::uint32_t path = 0;           // same, its path then, empty if it is UpstreamFile::path
    std::size_t edits = 0;            // offset into Library::bytes
};

struct ReleaseRun {
    std::uint32_t first = 0, count = 0, version = 0;
    std::uint32_t path = 0;           // like Version::path, or a URL
};

struct UpstreamFile {
    std::string path;
    bool built = false;               // made by upstream's build, so copies differ
    bool theirs = false;              // from another library in the data, with edits by this one
    std::vector<Version> versions;    // oldest first
    std::vector<ReleaseRun> runs;     // which releases carried which version
};

// What upstream's configure step does to one statement of a file.
struct Setting {
    std::string file;                 // file name
    std::uint64_t from = 0, to = 0;   // units, 0 for none
};

struct Library {
    std::string name, home, browse, browse_commit;
    bool fork = false;                // of another library in the data
    bool overlay = false;             // a fork, and only the files it changed are here
    bool own = false;                 // from the user's own data, not stored
    std::vector<VersionRule> rules;
    std::vector<Setting> settings;
    std::vector<Release> releases;    // oldest first
    std::vector<std::string> strings;
    std::vector<std::uint64_t> units;
    std::vector<std::uint32_t> borrowed; // units upstream took from elsewhere, in order
    std::vector<UpstreamFile> files;
    std::string bytes;

    std::optional<std::uint32_t> version_at(const UpstreamFile& f, std::uint32_t release) const;

    // Calls fn(version index, unit ids) for every version, oldest first. Only the
    // versions still needed as a base stay in memory.
    void each_version(const UpstreamFile& f,
                      const std::function<void(std::uint32_t, const std::vector<std::uint32_t>&)>& fn) const;
    std::vector<std::uint32_t> version_units(const UpstreamFile& f, std::uint32_t version) const;

    // Calls fn(first, n) for the runs of unit ids that versions of the file added.
    void each_added_run(const UpstreamFile& f,
                        const std::function<void(std::uint32_t, std::uint32_t)>& fn) const;
};

struct Data {
    std::int32_t day = 0;             // when it was built
    std::vector<Library> libraries;
};

std::string encode_edits(const std::vector<Hunk>& hunks, const std::vector<std::uint32_t>& to);

std::string write_data(const Data& d);
Data read_data(std::string bytes);    // throws std::runtime_error if damaged

// "1.9" before "1.10".
bool natural_less(std::string_view a, std::string_view b);

// Whether a version is a release candidate, a beta or the like. base gets what it is
// one of: 1.2 for 1.2-rc1. Otherwise base is the version.
bool is_candidate(std::string_view label, std::string* base = nullptr);

std::string format_day(std::int32_t day);
std::int32_t parse_day(std::string_view iso);

} // namespace rsc

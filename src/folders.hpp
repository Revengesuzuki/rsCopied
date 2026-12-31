// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace rsc {

using Files = std::map<std::string, std::filesystem::path>;  // by the path inside the folder

[[noreturn]] void fail(const std::string& why);
std::string base_name(const std::string& path);
std::string plural(std::size_t n, const std::string& one, const std::string& many = "");

// Regular files only. Links may lead anywhere.
Files files_in(const std::filesystem::path& root);
// Nothing if it is too big or cannot be read.
std::optional<std::string> read_file(const std::filesystem::path& p);
// Where the files of a release are. An archive often has one folder with everything in it.
std::filesystem::path unpacked(const std::filesystem::path& root);
// Where out really is. It may not be in one of the folders that are only read.
std::filesystem::path place_for(const std::filesystem::path& out, const std::vector<std::filesystem::path>& read_only);

} // namespace rsc

#pragma once

#include <filesystem>
#include <string>
#include <string_view>

namespace entrelis::format {

// Archive names are untrusted UTF-8. Accept one file name that is safe on every supported platform:
// no separators, drive letters, control or text-direction characters, or Windows device names.
bool isPortableName(std::string_view name) noexcept;

// The name to store for a source file, or an empty string when the name is not portable.
std::string portableName(const std::filesystem::path& source);

std::string toUtf8(const std::filesystem::path& path);
std::filesystem::path fromUtf8(std::string_view text);

} // namespace entrelis::format

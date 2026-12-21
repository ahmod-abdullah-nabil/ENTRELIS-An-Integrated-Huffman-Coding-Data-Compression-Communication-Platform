#include "ArchiveName.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <optional>
#include <system_error>

namespace entrelis::format {
namespace {

// 255 UTF-16 units is the NTFS limit. Each needs at most three UTF-8 bytes.
constexpr std::size_t maximumUnits = 255;

// Decode one code point and advance. Overlong forms, surrogates and truncated sequences fail.
std::optional<char32_t> nextCodePoint(std::string_view& text) noexcept
{
    const auto lead = static_cast<unsigned char>(text.front());
    const std::size_t length = lead < 0x80 ? 1 : lead >= 0xc2 && lead < 0xe0 ? 2 : lead >= 0xe0 && lead < 0xf0 ? 3
        : lead >= 0xf0 && lead < 0xf5 ? 4 : 0;
    if (length == 0 || length > text.size()) { return {}; }
    char32_t point = length == 1 ? lead : lead & (0x7fu >> length);
    for (std::size_t i = 1; i < length; ++i) {
        const auto next = static_cast<unsigned char>(text[i]);
        if ((next & 0xc0u) != 0x80u) { return {}; }
        point = (point << 6) | (next & 0x3fu);
    }
    constexpr std::array<char32_t, 5> smallest{0, 0, 0x80, 0x800, 0x10000};
    if (point < smallest[length] || point > 0x10ffff || (point >= 0xd800 && point <= 0xdfff)) { return {}; }
    text.remove_prefix(length);
    return point;
}

bool allowed(char32_t point) noexcept
{
    const bool control = point < 0x20 || (point >= 0x7f && point < 0xa0);
    // Direction overrides can disguise an extension, such as "gpj.exe" shown as "exe.jpg".
    const bool direction = (point >= 0x202a && point <= 0x202e) || (point >= 0x2066 && point <= 0x2069);
    const bool reserved = point < 0x80 && std::string_view("<>:\"/\\|?*").find(static_cast<char>(point)) != std::string_view::npos;
    return !control && !direction && !reserved;
}

bool isDeviceName(std::string_view name) noexcept
{
    auto stem = name.substr(0, name.find('.'));
    while (!stem.empty() && stem.back() == ' ') { stem.remove_suffix(1); }
    const auto matches = [](std::string_view text, std::string_view expected) {
        return std::ranges::equal(text, expected, [](char lhs, char rhs) {
            return (lhs >= 'a' && lhs <= 'z' ? static_cast<char>(lhs - 'a' + 'A') : lhs) == rhs;
        });
    };
    for (const std::string_view device : {"CON", "PRN", "AUX", "NUL"}) {
        if (matches(stem, device)) { return true; }
    }
    return stem.size() == 4 && stem[3] >= '1' && stem[3] <= '9' &&
        (matches(stem.substr(0, 3), "COM") || matches(stem.substr(0, 3), "LPT"));
}

} // namespace

bool isPortableName(std::string_view name) noexcept
{
    if (name.empty() || name.back() == '.' || name.back() == ' ' || isDeviceName(name)) { return false; }
    std::size_t units = 0;
    while (!name.empty()) {
        const auto point = nextCodePoint(name);
        if (!point || !allowed(*point)) { return false; }
        units += *point > 0xffff ? 2 : 1;
        if (units > maximumUnits) { return false; }
    }
    return true;
}

std::string portableName(const std::filesystem::path& source)
{
    try {
        auto name = toUtf8(source.filename());
        return isPortableName(name) ? name : std::string{};
    } catch (const std::system_error&) {
        // The file system allows names that are not valid Unicode. The archive does not.
        return {};
    }
}

std::string toUtf8(const std::filesystem::path& path)
{
    const auto text = path.u8string();
    return {text.begin(), text.end()};
}

std::filesystem::path fromUtf8(std::string_view text)
{
    return std::filesystem::path(std::u8string(text.begin(), text.end()));
}

} // namespace entrelis::format

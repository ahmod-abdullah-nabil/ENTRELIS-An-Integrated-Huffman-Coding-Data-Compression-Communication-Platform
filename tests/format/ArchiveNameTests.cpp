#include "format/ArchiveName.hpp"

#include <gtest/gtest.h>

using namespace entrelis::format;

TEST(ArchiveName, AcceptsOrdinaryAndUnicodeNames)
{
    for (const std::string_view name : {"letter.txt", "archive.tar.gz", ".profile", "my notes (2).txt", "CONSOLE.txt", "com10",
             "caf\xc3\xa9.txt", "\xe0\xa6\xac\xe0\xa6\xbe.txt", "\xf0\x9f\x8c\x8d.png"}) {
        EXPECT_TRUE(isPortableName(name)) << name;
        EXPECT_EQ(portableName("folder" / fromUtf8(name)), name);
    }
    EXPECT_TRUE(isPortableName(std::string(255, 'a')));
}

TEST(ArchiveName, RejectsPathsControlCharactersAndDeviceNames)
{
    using namespace std::string_view_literals;
    for (const auto name : {""sv, "."sv, ".."sv, "../up"sv, "a/b"sv, "a\\b"sv, "C:x"sv, "name."sv, "name "sv, "a\nb"sv, "a\0b"sv,
             "what?"sv, "CON"sv, "nul.txt"sv, "Com1.log"sv, "LPT9"sv, "aux .txt"sv,
             "photo\xe2\x80\xaegpj.exe"sv,  // right-to-left override
             "\xc0\xaf"sv,                   // overlong slash
             "\xed\xa0\x80"sv,              // surrogate
             "\xe2\x80"sv, "\xff"sv}) {
        EXPECT_FALSE(isPortableName(name)) << name;
    }
    EXPECT_FALSE(isPortableName(std::string(256, 'a')));
}

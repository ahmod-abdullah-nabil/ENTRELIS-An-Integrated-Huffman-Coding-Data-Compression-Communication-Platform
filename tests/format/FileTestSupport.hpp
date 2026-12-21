#pragma once

#include "core/analysis/FrequencyAnalyzer.hpp"

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <iterator>
#include <random>

class FileTest : public testing::Test
{
protected:
    using Byte = entrelis::core::Byte;
    std::filesystem::path directory;

    void SetUp() override
    {
        const auto candidate = std::filesystem::temp_directory_path() /
            ("entrelis-test-" + std::to_string(std::random_device{}()));
        ASSERT_TRUE(std::filesystem::create_directory(candidate));
        directory = candidate;
    }

    void TearDown() override
    {
        if (!directory.empty()) {
            std::filesystem::remove_all(directory);
        }
    }

    static void write(const std::filesystem::path& path, std::span<const Byte> bytes)
    {
        std::ofstream file(path, std::ios::binary);
        ASSERT_TRUE(file);
        if (!bytes.empty()) {
            file.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        }
        file.close();
        ASSERT_TRUE(file);
    }

    static std::vector<Byte> read(const std::filesystem::path& path)
    {
        std::ifstream file(path, std::ios::binary);
        EXPECT_TRUE(file);
        return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
    }
};

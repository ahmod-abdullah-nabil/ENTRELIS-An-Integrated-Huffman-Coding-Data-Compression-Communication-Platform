#pragma once

#include "core/analysis/FrequencyAnalyzer.hpp"

#include <filesystem>
#include <fstream>

namespace entrelis::format::detail {

inline constexpr std::size_t chunkSize = 64 * 1024;
using Buffer = std::array<core::Byte, chunkSize>;

std::ifstream openInput(const std::filesystem::path& path);
std::span<const core::Byte> readChunk(std::ifstream& input, Buffer& buffer);
void writeBytes(std::ostream& output, std::span<const core::Byte> bytes);

class StagedOutput
{
public:
    explicit StagedOutput(const std::filesystem::path& destination);
    ~StagedOutput();
    StagedOutput(const StagedOutput&) = delete;
    StagedOutput& operator=(const StagedOutput&) = delete;

    std::ostream& stream() noexcept;
    void publish();

private:
    std::filesystem::path destination_;
    std::filesystem::path directory_;
    std::filesystem::path temporary_;
    std::ofstream output_;
    void cleanup() noexcept;
};

} // namespace entrelis::format::detail

namespace entrelis::format {

void copyToNewFile(const std::filesystem::path& source, const std::filesystem::path& destination);

} // namespace entrelis::format

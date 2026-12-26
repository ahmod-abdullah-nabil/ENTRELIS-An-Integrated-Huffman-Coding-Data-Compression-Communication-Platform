#pragma once

#include "core/analysis/FrequencyAnalyzer.hpp"

#include <filesystem>
#include <fstream>
#include <optional>

namespace entrelis::format {

// Only the specific file shown in the replacement prompt may be replaced.
struct ExistingFile
{
    std::filesystem::path path;
    std::uintmax_t size;
    std::filesystem::file_time_type modified;

    static ExistingFile inspect(const std::filesystem::path& path);
    bool operator==(const ExistingFile&) const = default;
};

using Replacement = std::optional<ExistingFile>;

void copyFile(const std::filesystem::path& source, const std::filesystem::path& destination,
    const Replacement& replacement = {});
void writeFile(const std::filesystem::path& destination, std::span<const core::Byte> bytes,
    const Replacement& replacement = {});

} // namespace entrelis::format

namespace entrelis::format::detail {

inline constexpr std::size_t chunkSize = 64 * 1024;
using Buffer = std::array<core::Byte, chunkSize>;

std::ifstream openInput(const std::filesystem::path& path);
std::span<const core::Byte> readChunk(std::ifstream& input, Buffer& buffer);
void writeBytes(std::ostream& output, std::span<const core::Byte> bytes);

class StagedOutput
{
public:
    explicit StagedOutput(const std::filesystem::path& destination, const Replacement& replacement = {},
        const std::filesystem::path& source = {});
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
    Replacement replacement_;
    void cleanup() noexcept;
};

} // namespace entrelis::format::detail

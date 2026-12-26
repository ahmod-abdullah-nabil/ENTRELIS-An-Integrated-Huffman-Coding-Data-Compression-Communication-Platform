#pragma once

#include "CompressionReport.hpp"
#include "FileIo.hpp"

namespace entrelis::format {

class FileCompressor
{
public:
    CompressionSnapshot analyze(const std::filesystem::path& source) const;
    void compress(const std::filesystem::path& source, const std::filesystem::path& destination) const;
    CompressionSnapshot compressWithReport(const std::filesystem::path& source,
        const std::filesystem::path& destination, CompressionObserver* observer = nullptr,
        const Replacement& replacement = {}) const;
};

} // namespace entrelis::format

#pragma once

#include "core/analysis/FrequencyAnalyzer.hpp"

namespace entrelis::format {

class Crc32
{
public:
    void update(std::span<const core::Byte> bytes) noexcept;
    std::uint32_t value() const noexcept;

private:
    std::uint32_t state_ = 0xffffffffu;
};

} // namespace entrelis::format

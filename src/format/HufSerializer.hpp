#pragma once

#include "HufFileHeader.hpp"

namespace entrelis::format {

class HufSerializer
{
public:
    static HufHeaderBytes serialize(const HufFileHeader& header);
};

} // namespace entrelis::format

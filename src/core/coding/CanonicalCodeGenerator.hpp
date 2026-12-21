#pragma once

#include "CanonicalCode.hpp"

namespace entrelis::core {

class CanonicalCodeGenerator
{
public:
    static CanonicalCodeTable generate(const CodeLengths& lengths);
};

} // namespace entrelis::core

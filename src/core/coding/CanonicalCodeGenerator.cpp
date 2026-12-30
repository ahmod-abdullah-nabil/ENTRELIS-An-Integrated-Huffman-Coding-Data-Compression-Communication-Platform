#include "CanonicalCodeGenerator.hpp"

#include <algorithm>
#include <stdexcept>
#include <utility>

namespace entrelis::core {
namespace {

// Carry across a bit vector because a codeword can be wider than a machine integer.
bool increment(CanonicalCode& code)
{
    for (auto it = code.rbegin(); it != code.rend(); ++it) {
        if (*it == 0) {
            *it = 1;
            return true;
        }
        *it = 0;
    }
    return false;
}

} // namespace

// Canonical codes - reproduce the same bit patterns from the stored lengths alone.
CanonicalCodeTable CanonicalCodeGenerator::generate(const CodeLengths& lengths)
{
    std::vector<std::pair<std::uint16_t, std::size_t>> symbols;
    for (std::size_t symbol = 0; symbol < lengths.size(); ++symbol) {
        const auto length = lengths[symbol];
        if (length > maximumCodeLength) {
            throw std::invalid_argument("Huffman code length exceeds 255 bits");
        }
        if (length != 0) {
            symbols.emplace_back(length, symbol);
        }
    }

    CanonicalCodeTable table;
    if (symbols.empty()) {
        return table;
    }
    if (symbols.size() == 1 && symbols.front().first != 1) {
        throw std::invalid_argument("A single-symbol Huffman table requires a one-bit code");
    }
    // Order by length, then by byte value; extending a code with zeros shifts it left.
    std::sort(symbols.begin(), symbols.end());
    CanonicalCode code;
    for (const auto& [length, symbol] : symbols) {
        if (!code.empty() && !increment(code)) {
            throw std::invalid_argument("Oversubscribed Huffman code lengths");
        }
        code.resize(length, 0);
        table[symbol] = code;
    }
    // A complete canonical tree consumes the last slot at its maximum depth.
    if (symbols.size() > 1 && increment(code)) {
        throw std::invalid_argument("Incomplete Huffman code lengths");
    }
    return table;
}

} // namespace entrelis::core

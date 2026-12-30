#include "core/coding/HuffmanDecoder.hpp"
#include "core/coding/HuffmanEncoder.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <stdexcept>
#include <utility>
#include <vector>

namespace {

using namespace entrelis::core;
using Clock = std::chrono::steady_clock;
using Seconds = std::chrono::duration<double>;

// Benchmark - time repeated in-memory encoding and decoding independently of the desktop UI.
void benchmark(const std::filesystem::path& path)
{
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    const auto size = file.tellg();
    if (size <= 0) { throw std::runtime_error("Missing or empty input: " + path.string()); }
    std::vector<Byte> input(static_cast<std::size_t>(size));
    if (!file.seekg(0).read(reinterpret_cast<char*>(input.data()), size)) {
        throw std::runtime_error("Cannot read " + path.string());
    }

    const auto repeat = std::clamp<std::size_t>(1'048'576 / input.size(), 1, 1000);
    std::array<double, 9> encode{}, decode{};
    const auto roundTrip = [&] {
        const auto start = Clock::now();
        const auto packed = HuffmanEncoder::encode(input);
        const auto split = Clock::now();
        const auto output = HuffmanDecoder::decode(
            packed.payload, packed.codeLengths, packed.payloadBits, packed.originalSize);
        const auto end = Clock::now();
        if (output != input) { throw std::runtime_error("Byte mismatch for " + path.string()); }
        return std::pair{Seconds(split - start).count(), Seconds(end - split).count()};
    };
    roundTrip();
    for (std::size_t i = 0; i < encode.size(); ++i) {
        for (std::size_t j = 0; j < repeat; ++j) {
            const auto [encoding, decoding] = roundTrip();
            encode[i] += encoding;
            decode[i] += decoding;
        }
    }
    std::ranges::sort(encode);
    std::ranges::sort(decode);
    const auto mib = double(repeat * input.size()) / 1'048'576.0;
    std::cout << "| " << path.filename().string() << " | " << input.size() << " | " << repeat
              << " | " << std::fixed << std::setprecision(2) << mib / encode[encode.size() / 2]
              << " | " << mib / decode[decode.size() / 2] << " |\n";
}

} // namespace

int main(int argc, char** argv)
{
    if (argc > 2) {
        std::cerr << "Usage: entrelis_benchmark [examples/input]\n";
        return 2;
    }
    try {
        const std::filesystem::path directory = argc == 2 ? argv[1] : "examples/input";
        std::cout << "| File | Bytes | Runs per batch | Encode MiB/s | Decode MiB/s |\n"
                     "| --- | ---: | ---: | ---: | ---: |\n";
        for (const auto* name : {"telegram.txt", "station-letter.txt", "alice-chapter-1.txt", "alice.txt"}) {
            benchmark(directory / name);
        }
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}

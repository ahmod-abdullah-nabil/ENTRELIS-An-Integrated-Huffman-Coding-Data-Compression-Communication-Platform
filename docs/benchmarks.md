# How fast is the Huffman codec?

The full [Alice text](../examples/input/alice.txt) encoded at **44.49 MiB/s** and decoded at **46.08 MiB/s** in this run. Each operation starts with a fresh codec. Short inputs spend a larger share of the time building the codebook.

| File | Bytes | Runs per batch | Encode MiB/s | Decode MiB/s |
| --- | ---: | ---: | ---: | ---: |
| telegram.txt | 191 | 1000 | 16.95 | 24.22 |
| station-letter.txt | 1372 | 764 | 53.37 | 48.32 |
| alice-chapter-1.txt | 11778 | 89 | 44.40 | 46.72 |
| alice.txt | 151076 | 6 | 44.49 | 46.08 |

## Reproduce the measurement

Run these commands from the project root with a C++20 compiler, CMake 3.25 or later and Ninja. The benchmark builds without Qt or GoogleTest.

```sh
cmake -S . -B out/build/bench -G Ninja -DCMAKE_BUILD_TYPE=Release -DENTRELIS_BUILD_GUI=OFF
cmake --build out/build/bench --target entrelis_benchmark
./out/build/bench/entrelis_benchmark examples/input
```

The argument defaults to `examples/input`. The program reads the four named files once each and prints a Markdown table. Missing or empty files and byte mismatches produce a nonzero exit code.

## What the numbers mean

- **Machine** — Intel Core i7-13650HX, Windows 11 x64, MSVC 19.52.37032, C++20 Release, one thread.
- **Method** — One warm-up round trip per file, then nine batches. A batch runs `floor(1,048,576 / input bytes)` round trips, limited to 1–1,000. Every result is checked byte for byte outside the timed intervals.
- **Throughput** — Original bytes processed per batch divided by 1,048,576 and by the median batch duration in seconds. Encoding and decoding have separate timers and medians using `std::chrono::steady_clock`.
- **Scope** — Encoding includes frequency counting, tree construction, canonical assignment and bit packing. Decoding starts from the packed bytes, lengths and sizes. Disk access, archive headers, CRC32, the UI and network transfers are excluded.

Results depend on compiler, CPU, power settings and other programs. The [size comparison](results.md) covers the complete archives, including header overhead. The [benchmark source](../app/benchmark.cpp) shows the exact timed regions.

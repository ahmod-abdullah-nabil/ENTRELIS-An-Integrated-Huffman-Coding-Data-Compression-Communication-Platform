add_library(entrelis_core STATIC
    analysis/FrequencyAnalyzer.cpp
    tree/HuffmanTree.cpp
    tree/HuffmanTreeBuilder.cpp
    coding/CanonicalCodeGenerator.cpp
    bitstream/BitWriter.cpp
    bitstream/BitReader.cpp
    coding/HuffmanEncoder.cpp
    coding/HuffmanDecoder.cpp
    statistics/CompressionStatistics.cpp
)
target_compile_features(entrelis_core PUBLIC cxx_std_20)
target_include_directories(entrelis_core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/..")

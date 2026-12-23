add_library(entrelis_format STATIC
    ArchiveName.cpp
    CompressionReport.cpp
    Crc32.cpp
    HufFileHeader.cpp
    HufSerializer.cpp
    HufDeserializer.cpp
    FileIo.cpp
    FileCompressor.cpp
    FileDecompressor.cpp
)
target_link_libraries(entrelis_format PUBLIC entrelis_core)

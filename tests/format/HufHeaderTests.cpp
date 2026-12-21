#include "format/HufFileHeader.hpp"

#include <gtest/gtest.h>

using namespace entrelis::format;

TEST(HufHeader, AcceptsFullDepthTableAndChecksMetadataBounds)
{
    HufFileHeader header;
    for (unsigned i = 0; i < 255; ++i) {
        header.codeLengths[i] = static_cast<std::uint16_t>(i + 1);
    }
    header.codeLengths[255] = 255;
    header.originalSize = 1;
    header.payloadBits = 255;
    EXPECT_NO_THROW(header.validate());
    header.payloadBits = 256;
    EXPECT_THROW(header.validate(), std::invalid_argument);
    header.originalSize = 0;
    header.payloadBits = 0;
    EXPECT_THROW(header.validate(), std::invalid_argument);
}

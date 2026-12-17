// The data role's own test: it reads a file kept outside the repository, or reports it skipped.
#include <gtest/gtest.h>

#include <cstdio>
#include <string>

namespace {

TEST(Data, DayFileStartsWithItsFirstLength) {
    const std::string path = std::string(DARKSTAR_DATA_DIR) + "/itch/01302020.NASDAQ_ITCH50";
    std::FILE* file = std::fopen(path.c_str(), "rb");
    if (file == nullptr) {
        GTEST_SKIP() << "no day file at " << path;
    }
    unsigned char length[2] = {};
    const std::size_t read = std::fread(length, 1, 2, file);
    std::fclose(file);
    ASSERT_EQ(read, 2U);
    EXPECT_EQ(length[0], 0x00);
    EXPECT_EQ(length[1], 0x0C);  // the first message, a 12 byte System Event
}

}  // namespace

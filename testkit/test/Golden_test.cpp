#include "darkstar/testkit/Golden.h"

#include <gtest/gtest.h>

#include <string>
#include <string_view>

namespace darkstar::testkit {
namespace {

TEST(GoldenDiff, EqualTextsHaveNoReport) {
    EXPECT_EQ(golden_diff("a\nb\n", "a\nb\n"), "");
    EXPECT_EQ(golden_diff("", ""), "");
}

TEST(GoldenDiff, ChangedByteNamesItsLineAndColumn) {
    EXPECT_EQ(golden_diff("ab\ncXe\n", "ab\ncde\n"),
              "first difference at line 2, column 2\n  expected: \"cde\\n\"\n  actual:   \"cXe\\n\"\n");
}

TEST(GoldenDiff, FinalNewlineMissingOrExtra) {
    EXPECT_EQ(golden_diff("abc", "abc\n"),
              "first difference at line 1, column 4\n  expected: \"abc\\n\"\n  actual:   \"abc\" then end of file\n");
    EXPECT_EQ(golden_diff("abc\n", "abc"),
              "first difference at line 1, column 4\n  expected: \"abc\" then end of file\n  actual:   \"abc\\n\"\n");
}

TEST(GoldenDiff, LongerAndShorter) {
    EXPECT_EQ(golden_diff("a\nb\n", "a\n"),
              "first difference at line 2, column 1\n  expected: end of file\n  actual:   \"b\\n\"\n");
    EXPECT_EQ(golden_diff("a\n", "a\nb\n"),
              "first difference at line 2, column 1\n  expected: \"b\\n\"\n  actual:   end of file\n");
    EXPECT_EQ(golden_diff("x\n", ""),
              "first difference at line 1, column 1\n  expected: end of file\n  actual:   \"x\\n\"\n");
}

TEST(GoldenDiff, InvisibleBytesAreShown) {
    using namespace std::string_view_literals;
    EXPECT_EQ(golden_diff("ab\r\n", "ab\n"),
              "first difference at line 1, column 3\n  expected: \"ab\\n\"\n  actual:   \"ab\\r\\n\"\n");
    EXPECT_EQ(golden_diff("ab \n", "ab\n"),
              "first difference at line 1, column 3\n  expected: \"ab\\n\"\n  actual:   \"ab \\n\"\n");
    EXPECT_EQ(golden_diff("a\0b\n"sv, "a\n"),
              "first difference at line 1, column 2\n  expected: \"a\\n\"\n  actual:   \"a\\x00b\\n\"\n");
}

}  // namespace
}  // namespace darkstar::testkit

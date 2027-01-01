#include "darkstar/messages/OrderSession.h"

#include "darkstar/testkit/Generators.h"
#include "darkstar/testkit/Property.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdint>
#include <optional>
#include <string_view>
#include <tuple>

namespace darkstar::messages {
namespace {

SessionName name_of(std::string_view text) {
    SessionName name{};
    EXPECT_EQ(text.size(), name.size());
    std::ranges::copy(text.substr(0, name.size()), name.begin());
    return name;
}

TEST(OrderSession, NamesAreEpochThenThread) {
    EXPECT_EQ(session_name({.epoch = 7, .thread = 1}), name_of("0000000701"));
    EXPECT_EQ(session_name({.epoch = 12'345'678, .thread = 90}), name_of("1234567890"));
    EXPECT_EQ(session_name({.epoch = 0, .thread = 0}), name_of("0000000000"));
    EXPECT_EQ(session_name({.epoch = largest_epoch, .thread = largest_thread}),
              name_of("9999999999"));
}

TEST(OrderSession, ParsesItsOwnNames) {
    EXPECT_EQ(parse_session_name(name_of("0000000701")), (OrderSession{.epoch = 7, .thread = 1}));
    EXPECT_EQ(parse_session_name(name_of("1234567890")),
              (OrderSession{.epoch = 12'345'678, .thread = 90}));
    EXPECT_EQ(parse_session_name(name_of("0000000000")), (OrderSession{.epoch = 0, .thread = 0}));
    EXPECT_EQ(parse_session_name(name_of("9999999999")),
              (OrderSession{.epoch = largest_epoch, .thread = largest_thread}));
}

// Blanks and signs in either part, and the characters just before and after the digits in ASCII
TEST(OrderSession, OnlyTenDigitsParse) {
    for (const std::string_view text : {"          ", " 000000701", "000000701 ", "00000 0701",
                                        "000000070/", "000000070:", "/000000701", "+000000701",
                                        "-000000701", "00000007-1", "00000007+1", "00000007 1",
                                        "00000007O1", "DARKSTAR01"}) {
        EXPECT_EQ(parse_session_name(name_of(text)), std::nullopt) << '"' << text << '"';
    }
    EXPECT_EQ(parse_session_name(SessionName{}), std::nullopt);
}

DARKSTAR_PROPERTY(OrderSession, AnySessionRoundTrips,
                  testkit::tuples(testkit::integers(0, largest_epoch),
                                  testkit::integers(0, largest_thread)),
                  [](const std::tuple<std::int64_t, std::int64_t>& drawn) {
    const OrderSession session{.epoch = static_cast<std::uint32_t>(std::get<0>(drawn)),
                               .thread = static_cast<std::uint8_t>(std::get<1>(drawn))};
    return parse_session_name(session_name(session)) == session;
});

TEST(OrderSession, OrderIdIsThePaddedName) {
    const ClOrdId id = cl_ord_id(name_of("0000000701"));
    EXPECT_EQ(std::string_view(id.data(), id.size()), "0000000701    ");
}

#ifdef DARKSTAR_ASSERTIONS
TEST(OrderSession, NumbersTooLargeAssert) {
    EXPECT_DEATH(static_cast<void>(session_name({.epoch = largest_epoch + 1, .thread = 0})),
                 "assertion failed: session\\.epoch <= largest_epoch");
    EXPECT_DEATH(static_cast<void>(session_name({.epoch = 0, .thread = largest_thread + 1})),
                 "assertion failed: session\\.epoch <= largest_epoch");
}
#endif

}  // namespace
}  // namespace darkstar::messages

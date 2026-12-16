#include "darkstar/platform/Assert.h"
#include "darkstar/platform/CorePlan.h"
#include "darkstar/platform/Endpoint.h"
#include "darkstar/platform/Error.h"
#include "darkstar/platform/Step.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <expected>

namespace darkstar::platform {
namespace {

struct Spinner {
    StepResult step() { return {StepResult::Kind::worked, 0}; }
};

struct NotAComponent {
    void step() {}
};

// Sizes that let seam results come back in two registers.
static_assert(sizeof(Error) == 8);
static_assert(sizeof(std::expected<std::size_t, Error>) == 16);
static_assert(sizeof(StepResult) == 16);
static_assert(sizeof(Datagram) == 40);  // a batch holds 32, so growth here costs every receive
static_assert(Component<Spinner>);
static_assert(!Component<NotAComponent>);

TEST(Error, OperationNamesAreTheOperations) {
    EXPECT_EQ(operation_name(Error::Operation::bind), "bind");
    EXPECT_EQ(operation_name(Error::Operation::receive), "receive");
    EXPECT_EQ(operation_name(Error::Operation::send), "send");
    EXPECT_EQ(operation_name(Error::Operation::open), "open");
    EXPECT_EQ(operation_name(Error::Operation::append), "append");
    EXPECT_EQ(operation_name(Error::Operation::flush), "flush");
    EXPECT_EQ(operation_name(Error::Operation::read), "read");
    EXPECT_EQ(operation_name(Error::Operation::free_space), "free_space");
    EXPECT_EQ(operation_name(Error::Operation::connect), "connect");
}

TEST(Assert, ReportsFileAndLineWhenOn) {
#ifdef DARKSTAR_ASSERTIONS
    EXPECT_DEATH(DARKSTAR_ASSERT(1 + 1 == 3), "Types_test\\.cpp:[0-9]+");
#else
    int evaluated = 0;
    DARKSTAR_ASSERT(++evaluated == 5);
    EXPECT_EQ(evaluated, 0);
#endif
}

TEST(CorePlan, StartsEmpty) {
    const CorePlan plan;
    EXPECT_TRUE(plan.off_path.empty());
}

}  // namespace
}  // namespace darkstar::platform

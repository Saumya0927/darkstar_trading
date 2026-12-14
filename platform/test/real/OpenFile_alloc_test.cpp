// open_file when an allocation fails part way: whatever it opened or created must be gone again.
// Its own program, because it replaces the global operator new.
#include "darkstar/platform/Machine.h"
#include "darkstar/testkit/ScratchDir.h"

#include <gtest/gtest.h>

#include <cstdlib>
#include <filesystem>
#include <new>
#include <string>

namespace {

int armed = -1;  // the allocation, counted from 0, that throws; -1: none

int open_descriptors() {
    int n = 0;
    for ([[maybe_unused]] const auto& entry : std::filesystem::directory_iterator("/proc/self/fd")) {
        ++n;
    }
    return n;
}

}  // namespace

void* operator new(std::size_t size) {
    if (armed == 0) {
        armed = -1;
        throw std::bad_alloc();
    }
    if (armed > 0) {
        --armed;
    }
    if (void* p = std::malloc(size == 0 ? 1 : size)) {  // NOLINT(cppcoreguidelines-no-malloc)
        return p;
    }
    throw std::bad_alloc();
}

void operator delete(void* p) noexcept { std::free(p); }  // NOLINT(cppcoreguidelines-no-malloc)
void operator delete(void* p, std::size_t) noexcept { std::free(p); }  // NOLINT(cppcoreguidelines-no-malloc)

namespace darkstar::platform {
namespace {

// Fails the first allocation of open_file, then the second, and so on until one call allocates
// nothing it cannot survive: after every failure the new file is gone and no descriptor is left.
TEST(OpenFileAlloc, EveryFailedAllocationLeavesNothing) {
    const testkit::ScratchDir dir("darkstar-alloc");
    Machine machine{CorePlan{}};
    int tried = 0;
    for (int k = 0; k < 100; ++k) {
        const std::string path = dir.file("j" + std::to_string(k));
        const int before = open_descriptors();
        bool threw = false;
        armed = k;
        try {
            auto file = machine.open_file(path, false);
            armed = -1;
            if (file) {
                break;  // allocation k was never reached: every earlier one has been tried
            }
        } catch (const std::bad_alloc&) {
            threw = true;
        }
        armed = -1;
        ++tried;
        EXPECT_EQ(open_descriptors(), before) << "allocation " << k << (threw ? " threw" : "");
        EXPECT_FALSE(std::filesystem::exists(path)) << "allocation " << k << " left the file";
    }
    EXPECT_GT(tried, 0);
}

}  // namespace
}  // namespace darkstar::platform

#pragma once

#include <vector>

namespace darkstar::platform {

struct CorePlan {
    std::vector<int> off_path;  // cores for threads off the hot path
};

}  // namespace darkstar::platform

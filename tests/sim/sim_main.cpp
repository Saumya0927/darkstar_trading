// Runs one scenario on one seed. The seed runner, darkstar_seeds, runs it over many.
#include "darkstar/testkit/Scenario.h"

#include <span>

namespace darkstar::tests {
std::span<const testkit::Scenario> scenarios();  // scenarios.cpp
}  // namespace darkstar::tests

int main(int argc, char** argv) { return darkstar::testkit::scenario_main(argc, argv, darkstar::tests::scenarios()); }

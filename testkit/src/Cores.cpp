#include "darkstar/testkit/Cores.h"

#include <sched.h>

namespace darkstar::testkit {

// Simulated cores ignore the host's affinity, so a run doesn't depend on where the test runs.
#ifdef DARKSTAR_PLATFORM_SIM
int first_allowed_core() { return 0; }
int other_allowed_core(int avoid) { return avoid == 0 ? 1 : 0; }
#else
int first_allowed_core() {
    cpu_set_t allowed;
    CPU_ZERO(&allowed);
    if (sched_getaffinity(0, sizeof allowed, &allowed) == 0) {
        for (int core = 0; core < CPU_SETSIZE; ++core) {
            if (CPU_ISSET(core, &allowed)) {
                return core;
            }
        }
    }
    return 0;
}

int other_allowed_core(int avoid) {
    cpu_set_t allowed;
    CPU_ZERO(&allowed);
    if (sched_getaffinity(0, sizeof allowed, &allowed) == 0) {
        for (int core = 0; core < CPU_SETSIZE; ++core) {
            if (core != avoid && CPU_ISSET(core, &allowed)) {
                return core;
            }
        }
    }
    return -1;
}
#endif

}  // namespace darkstar::testkit

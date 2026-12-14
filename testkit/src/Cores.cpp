#include "darkstar/testkit/Cores.h"

#include <sched.h>

namespace darkstar::testkit {

// In simulation, cores are the simulated machine's, never the host's: a run must not depend on
// which CPUs the test process may use.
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

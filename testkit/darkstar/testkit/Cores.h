#pragma once

namespace darkstar::testkit {

// The lowest CPU this process may run on, so tests pin to a core that exists on any host.
int first_allowed_core();

// An allowed CPU other than `avoid`, or -1 when this process may run on one CPU only.
int other_allowed_core(int avoid);

}  // namespace darkstar::testkit

#pragma once

namespace darkstar::sample {

// The ping pair's own exit codes; the framework's main uses 1 for a failed assemble and 2 for a
// command line it cannot parse.
inline constexpr int network_failed = 3;  // a send or receive failed
inline constexpr int file_failed = 4;     // a record could not be appended or made durable

} // namespace darkstar::sample

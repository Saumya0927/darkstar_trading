#pragma once

namespace darkstar::sample {

// Codes 1 and 2 belong to the framework (failed assemble, bad command line).
inline constexpr int network_failed = 3;  // a send or receive failed
inline constexpr int file_failed = 4;     // a record could not be appended or made durable

} // namespace darkstar::sample

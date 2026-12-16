#pragma once

#include <atomic>

namespace darkstar::sample::faults {

// The sample's real tests link with --wrap for these system calls
inline std::atomic<int> fdatasync_failures{0};  // EIO
inline std::atomic<int> recvmmsg_failures{0};   // ENOMEM
inline std::atomic<int> send_failures{0};       // EPERM, on a connected socket
inline std::atomic<int> sendto_failures{0};     // EPERM, to a named address

} // namespace darkstar::sample::faults

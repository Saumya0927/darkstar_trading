#include <chrono>
long now() { return std::chrono::sys_seconds::clock::now().time_since_epoch().count(); }

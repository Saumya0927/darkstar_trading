#include <chrono>
long t(std::time_t x) { return static_cast<long>(std::mktime(std::localtime(&x))); }

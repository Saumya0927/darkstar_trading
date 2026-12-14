#include <ctime>
long now() { timespec t{}; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_nsec; }

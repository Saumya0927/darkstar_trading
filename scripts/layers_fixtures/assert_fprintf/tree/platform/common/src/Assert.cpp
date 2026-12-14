#include <cstdio>
#include <cstdlib>
void fail(const char* e) { std::fprintf(stderr, "%s\n", e); std::abort(); }

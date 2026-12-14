#include <cstdlib>
int s() { return setenv("a", "b", 1); }
char* r(char* out) { return realpath("x", out); }
int m(char* name) { return mkstemp(name); }

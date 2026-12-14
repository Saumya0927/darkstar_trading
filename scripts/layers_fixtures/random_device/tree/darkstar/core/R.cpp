#include <random>
unsigned seed() { std::random_device r; return r(); }

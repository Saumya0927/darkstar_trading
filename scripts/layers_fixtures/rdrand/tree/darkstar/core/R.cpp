#include <immintrin.h>
__attribute__((target("rdrnd"))) unsigned long long draw() { unsigned long long v = 0; _rdrand64_step(&v); return v; }

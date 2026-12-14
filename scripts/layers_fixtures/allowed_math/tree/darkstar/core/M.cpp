#include <cmath>
double a(double x) { return std::sqrt(x) + std::floor(x) + std::fmod(x, 3.0); }
float b(float x) { return std::sqrt(x) + std::floor(x); }

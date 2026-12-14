#include <functional>
int apply(const std::function<int(int)>& f) { return f(3); }
int twice() { return apply([](int x) { return 2 * x; }); }

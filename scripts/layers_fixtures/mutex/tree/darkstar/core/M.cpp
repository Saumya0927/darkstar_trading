#include <mutex>
void guard(std::mutex& m) { m.lock(); m.unlock(); }

#include <atomic>
void wait_for(std::atomic<int>& a) { a.wait(0); }

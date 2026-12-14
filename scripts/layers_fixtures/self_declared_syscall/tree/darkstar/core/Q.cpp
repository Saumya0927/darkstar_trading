extern "C" long syscall(long number, ...);
long pid() { return syscall(39); }

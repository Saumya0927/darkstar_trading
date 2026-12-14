void call() { asm volatile("int $0x80"); }
void enter() { asm volatile("sysenter"); }
unsigned long long pmc() { return __builtin_ia32_rdpmc(0); }

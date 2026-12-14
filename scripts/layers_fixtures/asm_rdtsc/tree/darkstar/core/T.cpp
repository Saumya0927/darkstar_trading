unsigned long ticks() { unsigned lo, hi; asm volatile("rdtsc" : "=a"(lo), "=d"(hi)); return (static_cast<unsigned long>(hi) << 32) | lo; }

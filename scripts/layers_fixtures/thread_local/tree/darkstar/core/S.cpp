thread_local int depth = 0;
int enter() { return ++depth; }

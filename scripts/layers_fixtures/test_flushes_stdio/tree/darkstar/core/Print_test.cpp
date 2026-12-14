// A test file may flush stdio, as GoogleTest's inline code does; declared here to need no header.
extern "C" int fflush(void* stream);
int flush_all() { return fflush(nullptr); }

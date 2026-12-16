// Test files may call fflush, as GoogleTest's inline code does. Declared here to need no header.
extern "C" int fflush(void* stream);
int flush_all() { return fflush(nullptr); }

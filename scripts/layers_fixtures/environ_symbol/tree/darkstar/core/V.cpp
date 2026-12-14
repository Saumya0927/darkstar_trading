extern "C" char** environ;
char* first() { return environ[0]; }

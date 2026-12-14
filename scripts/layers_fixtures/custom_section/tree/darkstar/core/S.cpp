__attribute__((section("x"))) int counter = 0;
int next() { return ++counter; }

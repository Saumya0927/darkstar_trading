int one() { return 1; }
int two() { return 2; }
using Fn = int (*)();
extern const Fn table[];
const Fn table[] = {one, two};
int call(int i) { return table[i](); }

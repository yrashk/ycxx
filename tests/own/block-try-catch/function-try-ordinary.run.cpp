// [except.pre], [except.ctor], [basic.scope.param]: the function handler sees its parameter
// after the protected block's local has been destroyed.
// REQUIRES: linux
// PARITY: #1930
struct Problem {
  int code;
};

struct Counted {
  int* count;
  ~Counted() { ++*count; }
};

void fail() { throw Problem{1}; }

int calculate(int argument, int& destroyed) try {
  Counted local{&destroyed};
  if (argument < 0) fail();
  return argument + 1;
} catch (...) {
  return -argument + destroyed;
}

int main() {
  int destroyed = 0;
  if (calculate(4, destroyed) != 5 || destroyed != 1) return 1;
  if (calculate(-9, destroyed) != 11 || destroyed != 2) return 2;
  return 0;
}

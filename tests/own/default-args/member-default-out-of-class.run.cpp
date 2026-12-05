// ι (#300): the out-of-class definition of a member function of a non-template class may add a
// default argument, which calls after it use ([dcl.fct.default]/6).
// EXIT: 0
struct Counter {
  static constexpr int base_weight = 11;
  int value = 5;
  int scaled(int a, int b);
  int combined(int a, int b = 7);
  static int weight(int n);
};

int Counter::scaled(int a, int b = 2) { return a * b + value; }
int Counter::combined(int a = 3, int b) { return a * 10 + b; }
int Counter::weight(int n = base_weight) { return n; }

int main() {
  Counter c;
  Counter* p = &c;
  if (p->scaled(5) != 15) return 1;
  if (c.scaled(5, 3) != 20) return 2;
  if (c.combined() != 37 || c.combined(8) != 87) return 3;
  if ((Counter::weight)() != 11) return 4;
  return 0;
}

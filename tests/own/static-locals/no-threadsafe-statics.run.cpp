// #2548, -fno-threadsafe-statics: dynamically initialized static locals use inline byte guards
// without `__cxa_guard_*` calls, initialize once on first pass ([stmt.dcl]/3), and destroy in
// reverse order of construction ([basic.start.term]/1).
// FLAGS: -fno-threadsafe-statics
// EXIT: 0
// STDOUT: +1
// STDOUT: +2
// STDOUT: 42
// STDOUT: -2
// STDOUT: -1
extern "C" int putchar(int);

struct Guarded {
  int id;
  int value;
  Guarded(int i, int v) : id(i), value(v) {
    putchar('+');
    putchar('0' + id);
    putchar('\n');
  }
  ~Guarded() {
    putchar('-');
    putchar('0' + id);
    putchar('\n');
  }
};

int make_first(int x) {
  static Guarded a(1, x);
  return a.value;
}

int make_second(int x) {
  static Guarded b(2, x);
  return b.value;
}

int main() {
  int sum = make_first(19) + make_first(99) + make_second(2) + make_second(88);
  // 19 + 19 + 2 + 2 = 42
  putchar('0' + sum / 10);
  putchar('0' + sum % 10);
  putchar('\n');
  return sum == 42 ? 0 : 1;
}

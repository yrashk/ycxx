// The native side of linux_local_unwind's frames (#1931): the thrower and the handler. Each
// scenario throws through ycxx frames that have nothing to destroy; it runs the same against the
// peer compiler's own build of them.
extern "C" int through_member(int);
extern "C" int through_inline(int);
extern "C" int through_template(int);
extern "C" int through_lambda(int);
extern "C" int through_nested(int*, int);
extern "C" int thrown_through(int);

namespace {
int throw_at = -1;
}

extern "C" void may_throw(int at) {
  if (at == throw_at) throw at;
}

namespace {
// The value the scenario returned, or 100 + the `int` it threw.
template <class F>
int outcome(int at, F scenario) {
  throw_at = at;
  try {
    return scenario();
  } catch (int thrown) {
    return 100 + thrown;
  } catch (...) {
    return -1;
  }
}
}  // namespace

// 0, or the number of the first check that fails.
int main() {
  if (outcome(-1, [] { return through_member(3); }) != 1) return 1;
  if (outcome(3, [] { return through_member(3); }) != 103) return 2;
  if (outcome(-1, [] { return through_inline(4); }) != 5) return 3;
  if (outcome(4, [] { return through_inline(4); }) != 104) return 4;
  if (outcome(-1, [] { return through_template(5); }) != 20) return 5;
  if (outcome(5, [] { return through_template(5); }) != 105) return 6;
  if (outcome(-1, [] { return through_lambda(6); }) != 1) return 7;
  if (outcome(6, [] { return through_lambda(6); }) != 106) return 8;
  int count = 0;
  if (outcome(7, [&] { return through_nested(&count, 7); }) != 107 || count != 1) return 9;
  count = 0;
  if (outcome(-1, [&] { return through_nested(&count, 8); }) != 8 || count != 1) return 10;
  if (outcome(-1, [] { return thrown_through(9); }) != 109) return 11;
  if (outcome(-1, [] { return thrown_through(10); }) != 110) return 12;
  if (outcome(-1, [] { return thrown_through(3); }) != 4) return 13;
  return 0;
}

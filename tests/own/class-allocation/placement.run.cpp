// CHECKS: static-cast-s p-x d-a z-x t-v destroyed
#include "../coverage-checks.h"
// [expr.new], [new.delete.placement]: placement new of class type constructs the object in the
// given storage, with each form of initialization, also in a template ([specialized.construct]).
using Size = decltype(sizeof(0));
constexpr void* operator new(Size, void* p) noexcept { return p; }

static int destroyed;
struct S {
  int v;
  S(int x) : v(x) {}
  ~S() { destroyed += v; }
};
struct Point {
  int x, y;
};
struct Defaults {
  int a = 7;
  int b;
};

template <class T, class... A> T* construct_at(T* p, A... a) { return ::new (static_cast<void*>(p)) T(a...); }

union Storage {
  long long align;
  unsigned char bytes[64];
};
static void fill(unsigned char* b) {
  for (int i = 0; i < 64; ++i) b[i] = 0xa5;
}

using Coverage = ycxx_test::Checks<6>;

static int exercise(Coverage& checks) {
  Storage storage;
  unsigned char* buffer = storage.bytes;
  fill(buffer);
  S* s = new (buffer) S(3);
  checks.fail_if("static-cast-s", (static_cast<void*>(s) != static_cast<void*>(buffer) || s->v != 3) ? true : false);
  s->~S();
  Point* p = ::new (buffer) Point{4, 5};
  checks.fail_if("p-x", (p->x != 4 || p->y != 5) ? true : false);
  fill(buffer);
  Defaults* d = new (buffer) Defaults();  // value-initialization zero-fills b
  checks.fail_if("d-a", (d->a != 7 || d->b != 0) ? true : false);
  fill(buffer);
  Point* z = construct_at(static_cast<Point*>(static_cast<void*>(buffer)));  // T(): zero
  checks.fail_if("z-x", (z->x != 0 || z->y != 0) ? true : false);
  S* t = construct_at(static_cast<S*>(static_cast<void*>(buffer)), 6);
  checks.fail_if("t-v", (t->v != 6) ? true : false);
  t->~S();
  const int final_status = destroyed == 9 ? 0 : 6;
  checks.check("destroyed", final_status == 0);
  return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}

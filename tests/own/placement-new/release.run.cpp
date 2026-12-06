// CHECKS: e-code-7 a-allocations-1 e-code-8 evaluations kept a-allocations-5 usual-released-1
// CHECKS: usual-released-2
#include "../coverage-checks.h"
// #1135 [expr.new]/28: when the initialization of a new-expression's object exits by an exception,
// the deallocation function matching its allocation function releases the storage before the
// exception propagates. A placement function receives the storage and the new-placement's
// arguments, the values the allocation function received, evaluated once. A scalar initializer
// and a class constructor both release; with no matching function, or when the new-expression
// reuses storage, nothing is released. unit.linux_local_unwind's `placed` checks the same release
// against Clang's and GCC's throwers.
// REQUIRES: linux
// PARITY: #1930
// EXIT: 0
using Size = decltype(sizeof(0));
extern "C" void* malloc(Size);
extern "C" void free(void*);
struct Failure {
  int code;
};
int boom(int code) {
  if (code != 0) throw Failure{code};
  return 5;
}
void* operator new(Size, void* p) noexcept { return p; }

struct Arena {
  alignas(16) unsigned char storage[64];
  int allocations;
  int released;
  void* last;
  int last_tag;
};
void* operator new(Size, Arena& a, int tag) {
  ++a.allocations;
  a.last_tag = -1;
  return a.storage + 16 * tag;
}
void operator delete(void* p, Arena& a, int tag) noexcept {
  ++a.released;
  a.last = p;
  a.last_tag = tag;
}
// No placement deallocation function matches this one.
void* operator new(Size, Arena& a, char) {
  ++a.allocations;
  return a.storage;
}

// The usual functions, replaced to count the sized release.
static void* usual_last;
static Size usual_size;
static int usual_released;
void* operator new(Size n) { return malloc(n ? n : 1); }
void operator delete(void* p) noexcept { free(p); }
void operator delete(void* p, Size n) noexcept {
  usual_last = p;
  usual_size = n;
  ++usual_released;
  free(p);
}

struct S {
  int v;
  long w;
  explicit S(int code) : v(boom(code)), w(2) {}
};

static int evaluations;
int tag(int t) {
  ++evaluations;
  return t;
}

using Coverage = ycxx_test::Checks<8>;

static int exercise(Coverage& checks) {
  Arena a{};
  // A scalar placement new: the storage and the placement argument.
  try {
    new (a, 1) int(boom(7));
    return 1;
  } catch (const Failure& e) {
    checks.fail_if("e-code-7", (e.code != 7) ? true : false);
  }
  checks.fail_if("a-allocations-1", (a.allocations != 1 || a.released != 1 || a.last != a.storage + 16 || a.last_tag != 1) ? true : false);

  // A class: its constructor throws; the placement argument is evaluated once.
  try {
    new (a, tag(2)) S(8);
    return 4;
  } catch (const Failure& e) {
    checks.fail_if("e-code-8", (e.code != 8) ? true : false);
  }
  checks.fail_if("evaluations", (evaluations != 1 || a.allocations != 2 || a.released != 2 || a.last != a.storage + 32 || a.last_tag != 2) ? true : false);

  // Completed initializations keep their storage.
  int* kept = new (a, 3) int(boom(0));
  S* object = new (a, 0) S(0);
  checks.fail_if("kept", (*kept != 5 || object->v != 5 || a.released != 2) ? true : false);

  // No matching placement deallocation function: nothing is released.
  try {
    new (a, 'c') int(boom(9));
    return 8;
  } catch (const Failure&) {
  }
  checks.fail_if("a-allocations-5", (a.allocations != 5 || a.released != 2) ? true : false);

  // Reusing storage releases nothing.
  int raw = 0;
  try {
    ::new (static_cast<void*>(&raw)) int(boom(10));
    return 10;
  } catch (const Failure&) {
  }

  // The usual sized function, for a scalar and a class.
  try {
    new int(boom(11));
    return 11;
  } catch (const Failure&) {
  }
  checks.fail_if("usual-released-1", (usual_released != 1 || usual_size != sizeof(int) || !usual_last) ? true : false);
  try {
    new S(12);
    return 13;
  } catch (const Failure&) {
  }
  checks.fail_if("usual-released-2", (usual_released != 2 || usual_size != sizeof(S)) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}

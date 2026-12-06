// CHECKS: placement-new-arguments placement-object-usual-delete placement-init-throws
// CHECKS: placement-init-cleanup usual-init-throws usual-init-cleanup
#include "../coverage-checks.h"
// [class.free], [expr.new]/12, /28: a class's placement allocation functions, templates among
// them, take the size and then the new-placement's arguments. When the initialization throws,
// the class's matching deallocation function releases the storage: the placement one with the
// same parameters after the first, or, without a new-placement, its usual one.
// XFAIL: ycxx@darwin-arm64 Class exception handlers require Mach-O handler LSDA linking (#72)
#include <cstddef>
#include <cstdlib>

static int placed_news, placed_deletes, usual_deletes;
static int last_tag;
struct Failure {
  int code;
};

struct Thrower {
  int v;
  explicit Thrower(int x) : v(x) {
    if (x < 0) throw Failure{x};
  }
  static void* operator new(std::size_t n) { return std::malloc(n); }
  template <class Tag>
  static void* operator new(std::size_t n, Tag tag) {
    ++placed_news;
    last_tag = int(tag);
    return std::malloc(n);
  }
  static void operator delete(void* p, int tag) {
    ++placed_deletes;
    last_tag = tag;
    std::free(p);
  }
  static void operator delete(void* p) {
    ++usual_deletes;
    std::free(p);
  }
};

using Coverage = ycxx_test::Checks<6>;

static int exercise(Coverage& checks) {
  Thrower* t = new (7) Thrower(1);
  checks.fail_if("placement-new-arguments", placed_news != 1 || last_tag != 7 || t->v != 1);
  delete t;
  checks.fail_if("placement-object-usual-delete", usual_deletes != 1 || placed_deletes != 0);

  bool thrown = false;
  try {
    new (9) Thrower(-1);
  } catch (const Failure&) {
    thrown = true;
  }
  checks.check("placement-init-throws", thrown);
  checks.fail_if("placement-init-cleanup",
                 placed_news != 2 || placed_deletes != 1 || last_tag != 9 || usual_deletes != 1);

  thrown = false;
  try {
    new Thrower(-2);
  } catch (const Failure&) {
    thrown = true;
  }
  checks.check("usual-init-throws", thrown);
  checks.fail_if("usual-init-cleanup", usual_deletes != 2 || placed_deletes != 1);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}

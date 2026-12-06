// [class.free], [expr.new]/12, /28: a class's placement allocation functions, templates among
// them, take the size and then the new-placement's arguments. When the initialization throws,
// the class's matching deallocation function releases the storage: the placement one with the
// same parameters after the first, or, without a new-placement, its usual one.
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

int main() {
  Thrower* t = new (7) Thrower(1);
  if (placed_news != 1 || last_tag != 7 || t->v != 1) return 1;
  delete t;
  if (usual_deletes != 1 || placed_deletes != 0) return 2;

  try {
    new (9) Thrower(-1);
    return 3;
  } catch (const Failure&) {
  }
  if (placed_news != 2 || placed_deletes != 1 || last_tag != 9 || usual_deletes != 1) return 4;

  try {
    new Thrower(-2);
    return 5;
  } catch (const Failure&) {
  }
  if (usual_deletes != 2 || placed_deletes != 1) return 6;
  return 0;
}

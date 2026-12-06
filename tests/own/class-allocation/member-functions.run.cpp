// CHECKS: unsized-new unsized-delete sized-new sized-delete both-unsized-wins
// CHECKS: base-new-derived-size base-delete-derived-size template-new template-delete global-scope-skips
#include "../coverage-checks.h"
// [class.free], [expr.new]/12, [expr.delete]/9-10: a class's own allocation and deallocation
// functions, implicitly static, are found before the global ones, in the class or a base; a
// leading `::` skips them. In a class, the usual deallocation function without a size wins.
#include <cstddef>
#include <cstdlib>

static int news, unsized_deletes, sized_deletes;
static std::size_t last_new, last_delete;

struct Unsized {
  int v = 3;
  void* operator new(std::size_t n) {  // implicitly static
    ++news;
    last_new = n;
    return std::malloc(n);
  }
  void operator delete(void* p) {
    ++unsized_deletes;
    std::free(p);
  }
};

struct Sized {
  long a = 1, b = 2;
  static void* operator new(std::size_t n);
  static void operator delete(void* p, std::size_t n);
};
void* Sized::operator new(std::size_t n) {
  ++news;
  last_new = n;
  return std::malloc(n);
}
void Sized::operator delete(void* p, std::size_t n) {
  ++sized_deletes;
  last_delete = n;
  std::free(p);
}

struct Both {
  int v = 5;
  static void* operator new(std::size_t n) { return std::malloc(n); }
  static void operator delete(void* p, std::size_t) {
    ++sized_deletes;
    std::free(p);
  }
  static void operator delete(void* p) {
    ++unsized_deletes;
    std::free(p);
  }
};

struct Derived : Sized {
  char extra[24] = {};
};

template <class T>
struct Box {
  T value{};
  static void* operator new(std::size_t n) {
    ++news;
    last_new = n;
    return std::malloc(n);
  }
  static void operator delete(void* p, std::size_t n) {
    ++sized_deletes;
    last_delete = n;
    std::free(p);
  }
};

using Coverage = ycxx_test::Checks<10>;

static int exercise(Coverage& checks) {
  Unsized* u = new Unsized;
  checks.fail_if("unsized-new", news != 1 || last_new != sizeof(Unsized) || u->v != 3);
  delete u;
  checks.fail_if("unsized-delete", unsized_deletes != 1);

  Sized* s = new Sized;
  checks.fail_if("sized-new", news != 2 || last_new != sizeof(Sized) || s->b != 2);
  delete s;
  checks.fail_if("sized-delete", sized_deletes != 1 || last_delete != sizeof(Sized));

  delete new Both;
  checks.fail_if("both-unsized-wins", unsized_deletes != 2 || sized_deletes != 1);

  // Found in the base, with the derived class's size.
  Derived* d = new Derived;
  checks.fail_if("base-new-derived-size", news != 3 || last_new != sizeof(Derived));
  delete d;
  checks.fail_if("base-delete-derived-size", sized_deletes != 2 || last_delete != sizeof(Derived));

  Box<double>* box = new Box<double>;
  checks.fail_if("template-new", news != 4 || last_new != sizeof(Box<double>));
  delete box;
  checks.fail_if("template-delete", sized_deletes != 3 || last_delete != sizeof(Box<double>));

  // A leading `::` names the global functions.
  Unsized* g = ::new Unsized;
  ::delete g;
  checks.fail_if("global-scope-skips", news != 4 || unsized_deletes != 2);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}

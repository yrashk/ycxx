// [basic.lookup.unqual], [class.free]: an unqualified `operator new` or `operator delete` in a
// member function is found by ordinary unqualified lookup, which finds the class's own (or a
// base's, or an enclosing class's) before the global ones; `::operator new` names the global one.
// STDOUT-CHECKS: member-call*2 nested-class-call*2 base-class-call*2 placement-forwards*2 global-functions
// STDOUT: S::new 5
// STDOUT: S::delete
// STDOUT: S::new 7
// STDOUT: S::delete
// STDOUT: S::new 9
// STDOUT: S::delete
// STDOUT: S::new 11
// STDOUT: S::delete
// STDOUT: global 2 2
#include <cstddef>
#include <cstdio>
#include <cstdlib>

int global_news, global_deletes;
void* operator new(std::size_t n) {
  ++global_news;
  return std::malloc(n);
}
void operator delete(void* p) noexcept {
  ++global_deletes;
  std::free(p);
}
void operator delete(void* p, std::size_t) noexcept {
  ++global_deletes;
  std::free(p);
}

struct S {
  static void* operator new(std::size_t n) {
    std::printf("S::new %d\n", int(n));
    return std::malloc(n);
  }
  static void operator delete(void* p) {
    std::puts("S::delete");
    std::free(p);
  }
  // The usual pattern: a placement form forwards to the class's plain one.
  static void* operator new(std::size_t n, int) { return operator new(n + 6); }
  void* make() { return operator new(5); }
  void* placed() { return operator new(5, 1); }
  void release(void* p) { operator delete(p); }
  void* global() { return ::operator new(1); }
  struct Inner {
    void* make() { return operator new(7); }
  };
};
struct D : S {
  void* make() { return operator new(9); }
};
// No class allocation functions: the global ones.
struct Plain {
  void* make() { return operator new(3); }
  void release(void* p) { operator delete(p); }
};

int main() {
  S s;
  s.release(s.make());
  S::Inner inner;
  s.release(inner.make());
  D d;
  s.release(d.make());
  s.release(s.placed());
  Plain plain;
  plain.release(plain.make());
  void* g = s.global();
  ::operator delete(g);
  std::printf("global %d %d\n", global_news, global_deletes);
}

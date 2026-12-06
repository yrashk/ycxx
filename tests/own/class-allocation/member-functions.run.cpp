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

int main() {
  Unsized* u = new Unsized;
  if (news != 1 || last_new != sizeof(Unsized) || u->v != 3) return 1;
  delete u;
  if (unsized_deletes != 1) return 2;

  Sized* s = new Sized;
  if (news != 2 || last_new != sizeof(Sized) || s->b != 2) return 3;
  delete s;
  if (sized_deletes != 1 || last_delete != sizeof(Sized)) return 4;

  delete new Both;
  if (unsized_deletes != 2 || sized_deletes != 1) return 5;

  // Found in the base, with the derived class's size.
  Derived* d = new Derived;
  if (news != 3 || last_new != sizeof(Derived)) return 6;
  delete d;
  if (sized_deletes != 2 || last_delete != sizeof(Derived)) return 7;

  Box<double>* box = new Box<double>;
  if (news != 4 || last_new != sizeof(Box<double>)) return 8;
  delete box;
  if (sized_deletes != 3 || last_delete != sizeof(Box<double>)) return 9;

  // A leading `::` names the global functions.
  Unsized* g = ::new Unsized;
  ::delete g;
  if (news != 4 || unsized_deletes != 2) return 10;
  return 0;
}

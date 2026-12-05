// #765 [class.dtor]/16: an explicit call of a virtual destructor calls the final overrider of the
// object's dynamic type, through a template parameter or a typedef-name as through the class name.
// EXIT: 0
using Size = decltype(sizeof(0));
void* operator new(Size, void* p) noexcept { return p; }

int log;

struct Base {
  virtual ~Base() { log = log * 10 + 1; }
};
struct Derived : Base {
  ~Derived() override { log = log * 10 + 2; }
};
struct Implicit : Derived {
  int marker = 3;
};
struct Plain {
  ~Plain() { log = log * 10 + 4; }
};

template <class T> void destroy_at(T* p) noexcept { p->~T(); }
template <class T> void destroy_ref(T& r) { r.~T(); }
using BaseAlias = Base;

union Storage {
  long long align;
  unsigned char bytes[64];
};

int through_template() {
  Storage s;
  Base* b = new (s.bytes) Derived;
  log = 0;
  destroy_at(b);
  return log;
}
int through_alias() {
  Storage s;
  Base* b = new (s.bytes) Derived;
  log = 0;
  b->~BaseAlias();
  return log;
}
int implicit_overrider() {
  Storage s;
  Base& b = *new (s.bytes) Implicit;
  log = 0;
  destroy_ref(b);
  return log;
}
int own_class() {
  Storage s;
  Base& b = *new (s.bytes) Base;
  log = 0;
  b.~Base();
  return log;
}
int from_middle() {
  Storage s;
  Derived* d = new (s.bytes) Implicit;
  log = 0;
  d->~Derived();
  return log;
}
int heap() {
  Base* b = new Derived;
  log = 0;
  b->~Base();
  ::operator delete(b);
  return log;
}
int nonvirtual() {
  Storage s;
  Plain* p = new (s.bytes) Plain;
  log = 0;
  destroy_at(p);
  return log;
}

int main() {
  if (through_template() != 21) return 1;
  if (through_alias() != 21) return 2;
  if (implicit_overrider() != 21) return 3;
  if (own_class() != 1) return 4;
  if (from_middle() != 21) return 5;
  if (heap() != 21) return 6;
  if (nonvirtual() != 4) return 7;
  return 0;
}

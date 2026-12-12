// YCXX-only coverage gate: what this slice does not lower is diagnosed, never miscompiled.
// Explicit global deletion through a virtual destructor needs the final destructor and the
// global deallocator ([expr.delete]/10; #293). A braced argument in a parenthesized
// new-initializer needs list-initialization of the parameter (#293).
// XFAIL: clang Clang supports these.
// XFAIL: gcc GCC supports these.
struct Base {
  virtual ~Base();
};
void release(Base* b) { ::delete b; } //! error

struct Il {
  int a, b;
};
Il* braced() { return new Il({1, 2}); } //! error

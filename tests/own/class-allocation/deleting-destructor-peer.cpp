// Deletes deleting-destructor.run.cpp's objects through their virtual destructors: each call is
// to the deleting entry that test's compiler emitted ([expr.delete]/3, Itanium C++ ABI §5.1.4.3).
#include <cstddef>

struct B {
  int v;
  virtual ~B();
  static void* operator new(std::size_t);
  static void operator delete(void*);
  static void operator delete(void*, int);
};
struct Z {
  long a, b;
  virtual ~Z();
  static void operator delete(void*, std::size_t);
};
struct G {
  virtual ~G();
};
struct W {
  virtual ~W();
  static void operator delete(void*);
};
B* make_b();
B* make_e();
Z* make_z();
G* make_g();
W* make_w();

void peer_delete() {
  delete make_b();
  delete make_e();
  delete make_z();
  delete make_g();
  delete make_w();
}

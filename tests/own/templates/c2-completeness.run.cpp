// CHECKS: incomplete-pointer pointer-to-incomplete-pointer independent-incomplete-specialization
// CHECKS: default-null-pointer complete-specialization-access
#include "../coverage-checks.h"
// ζ c2 (#88): a class template specialization is implicitly instantiated only when a completely
// defined type is needed. Pointers to Bad<int>, whose member declaration would be ill-formed for
// int, and a function declaration with a Bad<long>& parameter never instantiate it; a template
// only declared so far can be named in pointers and declarations, and once defined, used
// completely ([temp.inst]/2, [temp.class], [basic.def.odr], [basic.types.general]). The
// pointers are never passed to an unqualified call: argument-dependent lookup looks into the
// pointee's class, which may instantiate it ([basic.lookup.argdep]).
// EXIT: 0
template<class T>
struct Bad {
  typename T::type member;
};

template<class T>
struct Later;

int touch(Bad<long>& r);

Later<int>* global = nullptr;

int read(Later<int>* p);

template<class T>
struct Later {
  T v;
};

int read(Later<int>* p) { return p->v; }

using Coverage = ycxx_test::Checks<5>;

static int exercise(Coverage& checks) {
  Bad<int>* p = nullptr;
  checks.fail_if("incomplete-pointer", (p != nullptr) ? true : false);
  Bad<int>** pp = &p;
  checks.fail_if("pointer-to-incomplete-pointer", (*pp != nullptr) ? true : false);
  Bad<char>* q = nullptr;
  checks.fail_if("independent-incomplete-specialization", (q != nullptr) ? true : false);
  checks.fail_if("default-null-pointer", (global != nullptr) ? true : false);
  Later<int> l{7};
  global = &l;
  checks.fail_if("complete-specialization-access", (read(global) != 7) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}

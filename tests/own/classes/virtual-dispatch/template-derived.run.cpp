// CHECKS: id-1 id-2 id-12 id-21
#include "../../coverage-checks.h"
// #1153 [class.virtual]: a class template whose bases are polymorphic: an ordinary class, a
// dependent specialization, and a template parameter. A member overrides without `virtual`.
// EXIT: 0

struct f {
  virtual ~f() {}
};
template <class C> struct h : f {};

struct Root {
  virtual ~Root() {}
  virtual int id() { return 1; }
  virtual int size() = 0;
};

template <class T> struct Sized : Root {
  int size() override { return int(sizeof(T)); }
  T value{};
};

template <class T> struct Twice : Sized<T> {
  int id() { return 2; }
  int size() override { return 2 * Sized<T>::size(); }
};

template <class Base> struct Mixin : Base {
  int id() override { return 10 + Base::id(); }
  virtual int extra() { return this->id() + this->size(); }
};

int id(Root& r) { return r.id(); }
int size(Root& r) { return r.size(); }

using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  h<char> x;
  f& base = x;
  (void)base;
  Sized<short> s;
  checks.fail_if("id-1", (id(s) != 1 || size(s) != 2 || s.value != 0) ? true : false);
  Twice<int> t;
  checks.fail_if("id-2", (id(t) != 2 || size(t) != 8) ? true : false);
  Mixin<Twice<char>> m;
  checks.fail_if("id-12", (id(m) != 12 || size(m) != 2 || m.extra() != 14) ? true : false);
  Mixin<Mixin<Sized<int>>> mm;
  const int final_status = id(mm) == 21 && mm.extra() == 25 ? 0 : 4;
  checks.check("id-21", final_status == 0);
  return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}

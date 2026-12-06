// CHECKS: b-f p-f i-get r-get sizeof-b
#include "../../coverage-checks.h"
// #1153 [class.virtual], [temp.inst]: a class template that declares virtual functions.
// EXIT: 0

template <class C>
class Buffer {
public:
  virtual ~Buffer() {}
  void set(C v) { value = v; }
  C get() { return fetch(); }
  int through_this() { return this->kind() * 10; }

protected:
  virtual C fetch() { return value; }
  virtual int kind() const { return int(sizeof(C)); }
  C value{};
};

struct Upper : Buffer<char> {
  char fetch() override { return char(value - 'a' + 'A'); }
  int kind() const override { return 6 + Buffer<char>::kind(); }
};

template <class T> struct B {
  virtual ~B() {}
  virtual T f() { return 1; }
};
struct D : B<int> {
  int f() override { return 2; }
};

template <class C> class sb {
public:
  virtual ~sb() {}

protected:
  virtual int f() { return 1; }
};

using Coverage = ycxx_test::Checks<5>;

static int exercise(Coverage& checks) {
  sb<char> s;
  D d;
  B<int>& b = d;
  checks.fail_if("b-f", (b.f() != 2) ? true : false);
  B<long> plain;
  B<long>* p = &plain;
  checks.fail_if("p-f", (p->f() != 1L) ? true : false);
  Buffer<int> i;
  i.set(40);
  checks.fail_if("i-get", (i.get() != 40 || i.through_this() != 40) ? true : false);
  Upper u;
  u.set('x');
  Buffer<char>& r = u;
  checks.fail_if("r-get", (r.get() != 'X' || r.through_this() != 70) ? true : false);
  const int final_status = sizeof(B<char>) == sizeof(void*) && sizeof(sb<char>) == sizeof(void*) ? 0 : 5;
  checks.check("sizeof-b", final_status == 0);
  return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}

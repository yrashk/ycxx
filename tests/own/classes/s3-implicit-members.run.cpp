// CHECKS: a-count copies b-c-v a-raw-0 dtors p-count q-count p-raw-1
#include "../coverage-checks.h"
// δ s3 (#86): implicitly declared default constructor, copy constructor, copy assignment and
// destructor: the default constructor runs members' constructors and default member
// initializers, copying copies memberwise using members' own copy constructors, the implicit
// destructor destroys members ([class.default.ctor], [class.copy.ctor], [class.copy.assign],
// [class.dtor]).
// EXIT: 0
int copies = 0;
int dtors = 0;

struct Copier {
  int v;
  Copier() : v(1) {}
  Copier(const Copier& o) : v(o.v) { ++copies; }
};

struct Bye {
  ~Bye() { ++dtors; }
};

struct Inner {
  int v;
  Inner() : v(2) {}
};

struct Holder {  // every special member function is implicit
  int count = 4;
  Copier c;
  int raw[2];
  Bye bye;
};

struct Plain {  // every special member function is implicit
  int count = 3;
  Inner in;
  int raw[2];
};

using Coverage = ycxx_test::Checks<8>;

static int exercise(Coverage& checks) {
  {
    Holder a;
    checks.fail_if("a-count", (a.count != 4 || a.c.v != 1) ? true : false);
    a.c.v = 5;
    a.raw[0] = 6;
    a.raw[1] = 7;
    Holder b = a;  // implicit copy constructor
    checks.fail_if("copies", (copies != 1) ? true : false);
    checks.fail_if("b-c-v", (b.c.v != 5 || b.raw[1] != 7 || b.count != 4) ? true : false);
    b.raw[0] = 0;
    checks.fail_if("a-raw-0", (a.raw[0] != 6) ? true : false);
  }
  checks.fail_if("dtors", (dtors != 2) ? true : false);  // a.bye and b.bye, via Holder's implicit destructor

  Plain p;
  checks.fail_if("p-count", (p.count != 3 || p.in.v != 2) ? true : false);
  p.in.v = 8;
  p.raw[0] = 9;
  p.raw[1] = 10;
  Plain q;
  q.count = 0;
  q = p;  // implicit copy assignment
  checks.fail_if("q-count", (q.count != 3 || q.in.v != 8 || q.raw[0] != 9 || q.raw[1] != 10) ? true : false);
  q.raw[1] = 0;
  checks.fail_if("p-raw-1", (p.raw[1] != 10) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}

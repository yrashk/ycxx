// CHECKS: measure-94 measure-10 ps-sides destroyed
#include "../coverage-checks.h"
// Local classes (#117), spec-only: a local class can derive from a namespace-scope class and
// override its virtual functions; calls through a base reference dispatch to the local class
// ([class.virtual], [class.local], [class.derived]).
struct Shape {
  virtual int area() const = 0;
  virtual int sides() const { return 0; }
  virtual ~Shape() = default;
};

int measure(const Shape& s) { return s.area() * 10 + s.sides(); }

using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  int destroyed = 0;
  {
    struct Square : Shape {
      int side;
      int* dtor_count;
      Square(int s, int* d) : side(s), dtor_count(d) {}
      int area() const override { return side * side; }
      int sides() const override { return 4; }
      ~Square() override { ++*dtor_count; }
    };
    struct Blob : Shape {
      int area() const override { return 1; }
    };
    Square sq(3, &destroyed);
    Blob b;
    checks.fail_if("measure-94", (measure(sq) != 94) ? true : false);
    checks.fail_if("measure-10", (measure(b) != 10) ? true : false);
    Shape* ps = &sq;
    checks.fail_if("ps-sides", (ps->sides() != 4) ? true : false);
  }
  checks.fail_if("destroyed", (destroyed != 1) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}

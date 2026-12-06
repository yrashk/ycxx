// CHECKS: q-value use-9 use-31 q-value-9
#include "../coverage-checks.h"
// #1178, [class.friend], [class.virtual]: hidden friends of an abstract class that call virtual
// functions, applied through references and to objects with constructors and destructors.
// EXIT: 0
class Shape {
    virtual int area() const noexcept = 0;
    virtual void grow(int) noexcept = 0;

public:
    virtual ~Shape() = default;
    friend int operator*(const Shape& s) noexcept { return s.area(); }
    friend bool operator!(const Shape& s) noexcept { return s.area() == 0; }
    friend Shape& operator++(Shape& s) noexcept { s.grow(1); return s; }
    friend Shape& operator*=(Shape& s, int n) noexcept { s.grow(n); return s; }
};
struct Square : Shape {
    int side = 0;
    int area() const noexcept override { return side * side; }
    void grow(int n) noexcept override { side += n; }
};
struct Line : Shape {
    int len = 1;
    int area() const noexcept override { return len; }
    void grow(int n) noexcept override { len += 10 * n; }
};
int use(Shape& s) noexcept { return *(++s *= 2); }

using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
    Square q;
    Line l;
    if (checks.fail_if("q-value", (!!q || !l) ? true : false))
      return 1;
    checks.fail_if("use-9", (use(q) != 9) ? true : false);
    checks.fail_if("use-31", (use(l) != 31) ? true : false);
    const int final_status = *q == 9 && *l == 31 ? 0 : 4;
    checks.check("q-value-9", final_status == 0);
    return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}

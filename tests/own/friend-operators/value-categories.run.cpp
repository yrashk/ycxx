// CHECKS: r-value-1 c-value-2 ref-3 static-cast r-result ref-result r-value-6 ref-7 r-value-8
// CHECKS: r-value-9 r-value-10 c-value-11 ref-12 named k-value counted copies
#include "../coverage-checks.h"
// #1178, [over.match.oper], [over.ics.rank]: hidden friends taking class operands by value and by
// reference; the operand's value category and cv-qualification choose among them.
// EXIT: 0
struct Ref {
    friend int operator+(Ref&) { return 1; }
    friend int operator+(const Ref&) { return 2; }
    friend int operator+(Ref&&) { return 3; }
    friend int operator~(const Ref&&) { return 4; }
    friend int operator~(const Ref&) { return 5; }
    friend int operator++(Ref&) { return 6; }
    friend int operator++(Ref&&) { return 7; }
    friend int operator*=(Ref&, Ref&) { return 8; }
    friend int operator*=(Ref&, const Ref&) { return 9; }
    friend int operator*=(Ref&, Ref&&) { return 10; }
    friend int operator*=(const Ref&, Ref&&) { return 11; }
    friend int operator*=(Ref&&, const Ref&) { return 12; }
};

struct Counted {
    int* copies;
    Counted(int* c) : copies(c) {}
    Counted(const Counted& o) : copies(o.copies) { ++*copies; }
    friend int operator!(Counted c) { return *c.copies; }
    friend Counted operator+=(Counted a, Counted b) { return Counted(a.copies); }
};

using Coverage = ycxx_test::Checks<17>;

static int exercise(Coverage& checks) {
    Ref r;
    const Ref c{};
    checks.fail_if("r-value-1", (+r != 1) ? true : false);
    checks.fail_if("c-value-2", (+c != 2) ? true : false);
    checks.fail_if("ref-3", (+Ref{} != 3) ? true : false);
    checks.fail_if("static-cast", (+static_cast<Ref&&>(r) != 3) ? true : false);
    checks.fail_if("r-result", (~r != 5 || ~c != 5) ? true : false);
    checks.fail_if("ref-result", (~Ref{} != 4 || ~static_cast<const Ref&&>(c) != 4) ? true : false);
    checks.fail_if("r-value-6", (++r != 6) ? true : false);
    checks.fail_if("ref-7", (++Ref{} != 7) ? true : false);
    checks.fail_if("r-value-8", ((r *= r) != 8) ? true : false);
    checks.fail_if("r-value-9", ((r *= c) != 9) ? true : false);
    checks.fail_if("r-value-10", ((r *= Ref{}) != 10) ? true : false);
    checks.fail_if("c-value-11", ((c *= Ref{}) != 11) ? true : false);
    checks.fail_if("ref-12", ((Ref{} *= c) != 12) ? true : false);
    Ref&& named = Ref{};
    checks.fail_if("named", (+named != 1) ? true : false);

    int copies = 0;
    Counted k(&copies);
    checks.fail_if("k-value", (!k != 1) ? true : false);
    checks.fail_if("counted", (!Counted(&copies) != 1) ? true : false);  // elided
    Counted sum = k += k;
    checks.fail_if("copies", (copies != 3) ? true : false);
    return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}

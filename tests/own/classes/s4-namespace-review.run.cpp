// CHECKS: n2-f f-result-1 f-result-12 v-value-1 v-value-2 q-y s-main c1-cvar h-result
#include "../coverage-checks.h"
// δ s4 (#86), from the namespaces' review: a block using-directive's names appear in the
// namespace enclosing both it and the nominated one ([namespace.udir]/2); using-directives and
// using-declarations of one block make one overload set ([over.match]); a block's
// using-declaration hides an enclosing block's local ([basic.scope.hiding]); qualified lookup
// follows a namespace's using-directives ([namespace.qual]/2), and they are transitive
// ([namespace.udir]/4); a namespace's own `main` is not the program's ([basic.start.main]); a
// variable with C language linkage is one variable in every namespace ([dcl.link]); a qualified
// type as the first parameter.
// EXIT: 0
namespace M { int x = 1; }
namespace N2 { int x = 2; int f() { using namespace M; return x; } }
namespace A { int f(int) { return 1; } int v = 1; }
namespace B { int f(long) { return 2; } }
namespace P { int y = 3; }
namespace Q { using namespace P; }
namespace R { using namespace Q; }
namespace S { int main() { return 7; } }
namespace C1 { extern "C" int cvar; }
namespace C2 { extern "C" int cvar; }
extern "C" int cvar = 5;
namespace T { struct Box { int v; }; }
int h(T::Box* b) { return b->v; }

using Coverage = ycxx_test::Checks<9>;

static int exercise(Coverage& checks) {
  checks.fail_if("n2-f", (N2::f() != 2) ? true : false);
  {
    using A::f;
    using B::f;
    checks.fail_if("f-result-1", (f(1) != 1 || f(1L) != 2) ? true : false);
  }
  {
    using namespace A;
    using namespace B;
    checks.fail_if("f-result-12", (f(1) * 10 + f(1L) != 12) ? true : false);
  }
  int v = 2;
  {
    using A::v;
    checks.fail_if("v-value-1", (v != 1) ? true : false);
  }
  checks.fail_if("v-value-2", (v != 2) ? true : false);
  checks.fail_if("q-y", (Q::y != 3 || R::y != 3) ? true : false);
  checks.fail_if("s-main", (S::main() != 7) ? true : false);
  checks.fail_if("c1-cvar", (C1::cvar + C2::cvar != 10) ? true : false);
  T::Box b{9};
  checks.fail_if("h-result", (h(&b) != 9) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}

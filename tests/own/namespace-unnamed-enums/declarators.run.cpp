// CHECKS: color a-kind b-kind-atom b-kind-1 p-a other
#include "../coverage-checks.h"
// #2595: an unnamed enumeration followed by init-declarators ([dcl.enum], [dcl.decl]), at
// namespace scope and as a class member with a default member initializer, as `<regex>`'s
// `enum { … } kind = __chr;` does. Its variables have the enumeration's own type.
// EXIT: 0
enum { red, green, blue } color = green, other;
enum : unsigned char { small, large } size{large};

struct Atom {
  enum { chr, cls, neg } kind = chr;
  int arg = 0;
};

struct Pair {
  enum { first = 3, second } a, b = second;
};

static_assert(__is_same(decltype(color), decltype(other)));
static_assert(__is_same(decltype(color), decltype(red)));
static_assert(!__is_same(decltype(color), int));
static_assert(sizeof(size) == 1);
static_assert(__is_same(decltype(Atom::kind), decltype(Atom::chr)));

using Coverage = ycxx_test::Checks<6>;

static int exercise(Coverage& checks) {
  checks.fail_if("color", (color != green || other != red || size != large) ? true : false);
  Atom a;
  checks.fail_if("a-kind", (a.kind != Atom::chr) ? true : false);
  Atom b{Atom::neg, 4};
  checks.fail_if("b-kind-atom", (b.kind != Atom::neg || b.arg != 4) ? true : false);
  b.kind = Atom::cls;
  checks.fail_if("b-kind-1", (b.kind + 0 != 1) ? true : false);
  Pair p{Pair::first};
  checks.fail_if("p-a", (p.a != Pair::first || p.b != Pair::second || p.b - p.a != 1) ? true : false);
  other = blue;
  const int final_status = other == blue ? 0 : 6;
  checks.check("other", final_status == 0);
  return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}

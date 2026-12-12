// CHECKS: block-value template-id-value grouped-value template-body-value namespace-value
#include "../coverage-checks.h"
// A name followed by a comma inside `T(...)` cannot end a grouped declarator, so the group is a
// functional conversion and the outer parentheses an initializer. With type names, the group is
// an abstract function declarator. [dcl.ambig.res], [stmt.ambig], [dcl.decl.general]
// EXIT: 0
struct Pair {
  int value;
  Pair(const char* text, int n) : value(text[0] - '0' + n) {}
};
template <class C> struct Span {
  int value;
  Span(C* text, int n) : value(text[n - 1] - '0') {}
};
struct Holder {
  int value;
  Holder(Pair p) : value(p.value) {}
  Holder(Span<char> s) : value(s.value * 2) {}
  Holder(Pair (*)(Holder, Holder)) : value(-1) {}
};

char text[] = "123";
int size = 3;
Holder at_namespace(Pair(text, size));
Holder declared(Pair(Holder, Holder));
static_assert(__is_same(decltype(declared), Holder(Pair (*)(Holder, Holder))));

template <class T> int in_template(T n) {
  Holder h(Pair(text, n));
  return h.value;
}

using Coverage = ycxx_test::Checks<5>;

static int exercise(Coverage& checks) {
  char input[] = "40 2";
  int n = 2;
  Holder block(Pair(input, n));
  Holder template_id(Span<char>(input, sizeof input - 1));
  Holder grouped(Pair((input), n));
  checks.fail_if("block-value", bool(block.value != 6));
  checks.fail_if("template-id-value", bool(template_id.value != 4));
  checks.fail_if("grouped-value", bool(grouped.value != 6));
  checks.fail_if("template-body-value", bool(in_template(4) != 5));
  checks.fail_if("namespace-value", bool(at_namespace.value != 4));
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}

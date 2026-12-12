// CHECKS: fundamental cv-ref pointer class-name class-identity unevaluated template-type
// CHECKS: template-expression before hash constant-address constant-equal
#include "../coverage-checks.h"
// [expr.typeid]/4, /5: typeid of a type, or of an expression that is not a polymorphic glvalue,
// designates the type_info object of the type, without references and top-level cv-qualifiers.
// The expression is an unevaluated operand. Names are Itanium C++ ABI type encodings (§2.9.3).
#include <typeinfo>

struct Plain { int value; };
struct Other { char c; };
using Alias = Plain;

int evaluated;
Plain make() {
  ++evaluated;
  return {1};
}

template <class T> const std::type_info& of() { return typeid(T); }
template <class T> const std::type_info& of_value(const T& value) { return typeid(value); }
template <class T> constexpr const std::type_info* id = &typeid(T);

constexpr const std::type_info* int_info = &typeid(int);
static_assert(typeid(int) == typeid(const int&));
static_assert(&typeid(Plain) == &typeid(Alias));
static_assert(int_info != &typeid(Plain));

static bool same(const char* a, const char* b) {
  while (*a && *a == *b) {
    ++a;
    ++b;
  }
  return *a == *b;
}

using Coverage = ycxx_test::Checks<12>;

static int exercise(Coverage& checks) {
  const int c = 0;
  checks.check("fundamental", typeid(int) == typeid(c) && same(typeid(double).name(), "d") &&
                                  same(typeid(unsigned long).name(), "m") && same(typeid(void).name(), "v") &&
                                  typeid(bool) != typeid(char));
  checks.check("cv-ref", typeid(const volatile int) == typeid(int&) && typeid(Plain) == typeid(const Plain&&));
  checks.check("pointer", same(typeid(const char*).name(), "PKc") && same(typeid(int*).name(), "Pi") &&
                              typeid(const char*) != typeid(char*) && typeid(char* const) == typeid(char*));
  checks.check("class-name", same(typeid(Plain).name(), "5Plain") && same(typeid(make()).name(), "5Plain"));
  checks.check("class-identity", &typeid(Plain) == &typeid(Alias) && typeid(Plain) != typeid(Other));
  checks.check("unevaluated", evaluated == 0);
  checks.check("template-type", &of<Plain>() == &typeid(Plain) && id<long> == &typeid(long) && *id<Other> == typeid(Other));
  checks.check("template-expression", &of_value(1.5f) == &typeid(float) && of_value(Plain{}) == typeid(Plain));
  checks.check("before", typeid(Plain).before(typeid(Other)) != typeid(Other).before(typeid(Plain)) &&
                             !typeid(int).before(typeid(int)));
  checks.check("hash", typeid(Plain).hash_code() == typeid(Alias).hash_code());
  checks.check("constant-address", int_info == &typeid(int));
  constexpr bool equal = typeid(Plain) == typeid(Alias);
  checks.check("constant-equal", equal);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}

// CHECKS: select-1 select-2 select-3 select-4
#include "../coverage-checks.h"
// Class and enum categories select distinct pointer overloads (#209).
// EXIT: 0
template<bool, bool, bool> struct Tag {};

template<class T>
using Signature = Tag<__is_enum(T), __is_union(T), __is_class(T)>;

enum class State;
union Storage;
struct Entry;

int select(Signature<int>*) { return 1; }
int select(Signature<const State>*) { return 2; }
int select(Signature<Storage>*) { return 3; }
int select(Signature<Entry>*) { return 4; }

using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  Tag<false, false, false>* other = nullptr;
  Tag<true, false, false>* enumeration = nullptr;
  Tag<false, true, false>* union_type = nullptr;
  Tag<false, false, true>* class_type = nullptr;

  checks.fail_if("select-1", (select(other) != 1) ? true : false);
  checks.fail_if("select-2", (select(enumeration) != 2) ? true : false);
  checks.fail_if("select-3", (select(union_type) != 3) ? true : false);
  checks.fail_if("select-4", (select(class_type) != 4) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}

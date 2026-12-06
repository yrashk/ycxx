// CHECKS: classify-1 classify-2 classify-3 classify-3-2
#include "../coverage-checks.h"
// Substituted member-pointer predicates select distinct pointer overloads (#209).
// EXIT: 0
template<bool, bool, bool> struct Tag {};

template<class T>
using Signature = Tag<__is_member_pointer(T), __is_member_object_pointer(T), __is_member_function_pointer(T)>;

template<class T> using Staged = Signature<T>;

struct Owner {
  int data;
};
using Data = int Owner::* const volatile;
using Method = int (Owner::*)(short) const & noexcept;
using Ordinary = int (*)(short);

int select(Tag<true, true, false>*) { return 1; }
int select(Tag<true, false, true>*) { return 2; }
int select(Tag<false, false, false>*) { return 3; }

template<class T> int classify() {
  Staged<T>* argument = nullptr;
  return select(argument);
}

using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  checks.fail_if("classify-1", (classify<Data>() != 1) ? true : false);
  checks.fail_if("classify-2", (classify<Method>() != 2) ? true : false);
  checks.fail_if("classify-3", (classify<Ordinary>() != 3) ? true : false);
  checks.fail_if("classify-3-2", (classify<Method&>() != 3) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}

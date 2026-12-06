// CHECKS: select-1 select-2 select-3 select-4
#include "../coverage-checks.h"
// Four type categories select four distinct pointer overloads (#209).
// EXIT: 0
template<bool, bool, bool> struct Tag {};

template<class T>
using Signature = Tag<__is_array(T), __is_pointer(T), __is_function(T)>;

struct Record;
using MemberPointer = int Record::*;
using Array = const int[2][3];
using Function = int(short);
using FunctionPointer = int (*const)(short);

int select(Signature<MemberPointer>*) { return 1; }
int select(Signature<Array>*) { return 2; }
int select(Signature<FunctionPointer>*) { return 3; }
int select(Signature<Function>*) { return 4; }

using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  Tag<false, false, false>* other = nullptr;
  Tag<true, false, false>* array = nullptr;
  Tag<false, true, false>* pointer = nullptr;
  Tag<false, false, true>* function = nullptr;

  checks.fail_if("select-1", (select(other) != 1) ? true : false);
  checks.fail_if("select-2", (select(array) != 2) ? true : false);
  checks.fail_if("select-3", (select(pointer) != 3) ? true : false);
  checks.fail_if("select-4", (select(function) != 4) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}

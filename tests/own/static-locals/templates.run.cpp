// CHECKS: count-1 count-2 count-1-2 count-1-3 count-3 count-2-2 scaled-11 scaled-22 scaled-12
// CHECKS: scaled-24 bc-next-1 bi-next bi2-next bc-next-2 slot-5 slot-slot
#include "../coverage-checks.h"
// ι (#291): each specialization of a function template is a distinct function, with its own
// static block variables ([temp.spec.general], [stmt.dcl]/3); calls of the same
// specialization share one variable. The same holds for member functions of class template
// specializations.
// EXIT: 0
template <class T>
int count() {
  static int n = 0;
  return ++n;
}

template <int N>
int scaled() {
  static int n = N * 10;
  return n += N;
}

template <class T>
struct Box {
  int next() {
    static int n = sizeof(T);
    return n++;
  }
};

template <class T>
T* slot() {
  static T value;
  return &value;
}

using Coverage = ycxx_test::Checks<16>;

static int exercise(Coverage& checks) {
  checks.fail_if("count-1", (count<int>() != 1) ? true : false);
  checks.fail_if("count-2", (count<int>() != 2) ? true : false);
  checks.fail_if("count-1-2", (count<char>() != 1) ? true : false);
  checks.fail_if("count-1-3", (count<long>() != 1) ? true : false);
  checks.fail_if("count-3", (count<int>() != 3) ? true : false);
  checks.fail_if("count-2-2", (count<char>() != 2) ? true : false);

  checks.fail_if("scaled-11", (scaled<1>() != 11) ? true : false);
  checks.fail_if("scaled-22", (scaled<2>() != 22) ? true : false);
  checks.fail_if("scaled-12", (scaled<1>() != 12) ? true : false);
  checks.fail_if("scaled-24", (scaled<2>() != 24) ? true : false);

  Box<char> bc;
  Box<int> bi;
  Box<int> bi2;
  checks.fail_if("bc-next-1", (bc.next() != 1) ? true : false);
  checks.fail_if("bi-next", (bi.next() != (int)sizeof(int)) ? true : false);
  checks.fail_if("bi2-next", (bi2.next() != (int)sizeof(int) + 1) ? true : false);
  checks.fail_if("bc-next-2", (bc.next() != 2) ? true : false);

  *slot<int>() = 5;
  *slot<long>() = 7;
  checks.fail_if("slot-5", (*slot<int>() != 5 || *slot<long>() != 7) ? true : false);
  checks.fail_if("slot-slot", (slot<int>() != slot<int>()) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}

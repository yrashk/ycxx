// CHECKS: which-1 which-2 which-3 which-4 len-3 len-4 which-1-2 which-2-2
#include "../coverage-checks.h"
// ζ c2 (#88): specializations with different arguments are distinct types, so ordinary
// functions overload on Box<int>& versus Box<long>& (and Arr<3>& versus Arr<4>&), and overload
// resolution picks the exact match even where the argument types would convert
// ([temp.type], [temp.class], [over.match.best]).
// EXIT: 0
template<class T>
struct Box {
  T v;
};

template<int N>
struct Arr {
  int data[N];
};

int which(Box<int>&) { return 1; }
int which(Box<long>&) { return 2; }
int which(Box<char>&) { return 3; }
int which(const Box<int>&) { return 4; }

int len(Arr<3>&) { return 3; }
int len(Arr<4>&) { return 4; }

using Coverage = ycxx_test::Checks<8>;

static int exercise(Coverage& checks) {
  Box<int> i{0};
  Box<long> l{0L};
  Box<char> c{'c'};
  const Box<int> ci{0};
  checks.fail_if("which-1", (which(i) != 1) ? true : false);
  checks.fail_if("which-2", (which(l) != 2) ? true : false);
  checks.fail_if("which-3", (which(c) != 3) ? true : false);
  checks.fail_if("which-4", (which(ci) != 4) ? true : false);
  Arr<3> a3{};
  Arr<4> a4{};
  checks.fail_if("len-3", (len(a3) != 3) ? true : false);
  checks.fail_if("len-4", (len(a4) != 4) ? true : false);
  Box<int>* pi = &i;
  Box<long>* pl = &l;
  checks.fail_if("which-1-2", (which(*pi) != 1) ? true : false);
  checks.fail_if("which-2-2", (which(*pl) != 2) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}

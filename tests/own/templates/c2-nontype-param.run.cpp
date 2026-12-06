// CHECKS: a-size a-sum-10 a-sum-20 b-size b-sum c-size c-sum d-sum
#include "../coverage-checks.h"
// ζ c2 (#88): a class template with an integral non-type parameter, used as an array bound of a
// data member and as a value in member functions; arguments are constant expressions, and a
// constexpr variable counts as one ([temp.param], [temp.arg.nontype], [temp.class]).
// EXIT: 0
template<int N>
struct Arr {
  int data[N];
  int size() const { return N; }
  int sum() const {
    int s = 0;
    for (int i = 0; i < N; ++i) s += data[i];
    return s;
  }
  void fill(int v) {
    for (int i = 0; i < N; ++i) data[i] = v;
  }
};

constexpr int three = 3;

using Coverage = ycxx_test::Checks<8>;

static int exercise(Coverage& checks) {
  Arr<4> a{{1, 2, 3, 4}};
  checks.fail_if("a-size", (a.size() != 4) ? true : false);
  checks.fail_if("a-sum-10", (a.sum() != 10) ? true : false);
  a.fill(5);
  checks.fail_if("a-sum-20", (a.sum() != 20) ? true : false);
  Arr<three> b{};
  checks.fail_if("b-size", (b.size() != 3) ? true : false);
  checks.fail_if("b-sum", (b.sum() != 0) ? true : false);
  Arr<2 * three + 1> c{};
  c.fill(2);
  checks.fail_if("c-size", (c.size() != 7) ? true : false);
  checks.fail_if("c-sum", (c.sum() != 14) ? true : false);
  Arr<1> d{{9}};
  checks.fail_if("d-sum", (d.sum() != 9) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}

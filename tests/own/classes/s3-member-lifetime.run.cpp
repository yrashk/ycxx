// CHECKS: expect-ctor m-fourth-id expect-all
#include "../coverage-checks.h"
// δ s3 (#86): members are initialized in declaration order whatever the order of the
// mem-initializer list, and destroyed after the destructor body in reverse declaration order;
// a member without a mem-initializer uses its default member initializer or its default
// constructor ([class.base.init], [class.dtor]).
// EXIT: 0
int log_[32];
int n = 0;

struct Part {
  int id;
  Part() : id(9) { log_[n++] = id; }
  Part(int i) : id(i) { log_[n++] = id; }
  ~Part() { log_[n++] = -id; }
};

struct Machine {
  Part first;
  Part second;
  Part third = Part(3);
  Part fourth;
  Machine() : second(2), first(1) { log_[n++] = 100; }  // still first, second, third, fourth
  ~Machine() { log_[n++] = -100; }
};

bool expect(const int* want, int count) {
  if (n != count) return false;
  for (int i = 0; i < count; i++)
    if (log_[i] != want[i]) return false;
  return true;
}

using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  {
    Machine m;
    int ctor[] = {1, 2, 3, 9, 100};
    checks.fail_if("expect-ctor", (!expect(ctor, 5)) ? true : false);
    checks.fail_if("m-fourth-id", (m.fourth.id != 9) ? true : false);
  }
  int all[] = {1, 2, 3, 9, 100, -100, -9, -3, -2, -1};
  checks.fail_if("expect-all", (!expect(all, 10)) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}

// CHECKS: expect-want1 expect-want2 expect-want3 expect-want4
#include "../coverage-checks.h"
// δ s3 (#86): automatic objects are destroyed at block exit in the reverse order of their
// construction, observed through a global log ([class.dtor], [stmt.dcl], [basic.life]).
// EXIT: 0
int log_[32];
int n = 0;

struct Noisy {
  int id;
  Noisy(int i) : id(i) { log_[n++] = id; }
  ~Noisy() { log_[n++] = -id; }
};

bool expect(const int* want, int count) {
  if (n != count) return false;
  for (int i = 0; i < count; i++)
    if (log_[i] != want[i]) return false;
  return true;
}

using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  {
    Noisy a(1);
    Noisy b(2);
    {
      Noisy c(3);
    }
    Noisy d(4);
  }
  int want1[] = {1, 2, 3, -3, 4, -4, -2, -1};
  checks.fail_if("expect-want1", (!expect(want1, 8)) ? true : false);

  n = 0;
  for (int i = 1; i <= 2; i++) {
    Noisy x(10 * i);
    Noisy y(10 * i + 1);
  }
  int want2[] = {10, 11, -11, -10, 20, 21, -21, -20};
  checks.fail_if("expect-want2", (!expect(want2, 8)) ? true : false);

  n = 0;
  {
    Noisy arr[3] = {Noisy(5), Noisy(6), Noisy(7)};
  }
  int want3[] = {5, 6, 7, -7, -6, -5};
  checks.fail_if("expect-want3", (!expect(want3, 6)) ? true : false);

  n = 0;
  if (true) {
    Noisy only(8);
  } else {
    Noisy never(9);
  }
  int want4[] = {8, -8};
  checks.fail_if("expect-want4", (!expect(want4, 2)) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}

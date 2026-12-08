// CHECKS: a-withdraw-120 a-withdraw-31 a-get a-count p-get
#include "../coverage-checks.h"
// δ s2 (#86): member functions declared in the class and defined out of class with a qualified
// name, implicit member access and calls in out-of-class definitions, a class with private
// data and public functions ([class.mfct], [class.mfct.non.static], [class.access]).
// EXIT: 0
class Account {
  long balance;
  int ops;

public:
  void open(long initial);
  bool withdraw(long amount);
  void deposit(long amount);
  long get() const;
  int count() const;
};

void Account::open(long initial) {
  balance = initial;
  ops = 0;
}

void Account::deposit(long amount) {
  balance += amount;
  ++ops;
}

bool Account::withdraw(long amount) {
  if (amount > get()) return false;
  balance -= amount;
  ops++;
  return true;
}

long Account::get() const { return balance; }
int Account::count() const { return ops; }

using Coverage = ycxx_test::Checks<5>;

static int exercise(Coverage& checks) {
  Account a;
  a.open(100);
  a.deposit(50);
  checks.fail_if("a-withdraw-120", (!a.withdraw(120)) ? true : false);
  checks.fail_if("a-withdraw-31", (a.withdraw(31)) ? true : false);
  checks.fail_if("a-get", (a.get() != 30) ? true : false);
  checks.fail_if("a-count", (a.count() != 2) ? true : false);
  Account* p = &a;
  p->deposit(5);
  checks.fail_if("p-get", (p->get() != 35 || p->count() != 3) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}

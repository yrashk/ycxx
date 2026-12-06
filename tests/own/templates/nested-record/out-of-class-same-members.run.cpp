// CHECKS: in-peek out-flush nin-peek
#include "../../coverage-checks.h"
// #1892: two class templates' member classes of the same name, each defined outside its class
// (`template <…> class O<…>::I { … };`, [temp.mem.class]), with members declared alike, as
// basic_istream's and basic_ostream's sentry are. Each definition's members are its own class's
// ([class.pre]/3): the qualifier's template arguments are part of the members' scope.
// EXIT: 0
template <class C, class T> struct In {
  int got = 0;
  class sentry;
  int peek();
};
template <class C, class T> struct Out {
  int put = 0;
  class sentry;
  int flush();
};
namespace n {
template <class C> struct In {
  class sentry;
  int peek();
};
}  // namespace n

template <class C, class T> class In<C, T>::sentry {
  bool ok_;

public:
  explicit sentry(In& in, bool noskip = false) : ok_(!noskip) { in.got += 10; }
  ~sentry() {}
  explicit operator bool() const { return ok_; }
  sentry(const sentry&) = delete;
  sentry& operator=(const sentry&) = delete;
};
template <class C, class T> class Out<C, T>::sentry {
  bool ok_;

public:
  explicit sentry(Out& out, bool noskip = false) : ok_(noskip) { out.put += 20; }
  ~sentry() {}
  explicit operator bool() const { return ok_; }
  sentry(const sentry&) = delete;
  sentry& operator=(const sentry&) = delete;
};
template <class C> class n::In<C>::sentry {
public:
  explicit sentry(In&, bool = false) {}
  ~sentry() {}
  explicit operator bool() const { return true; }
};

template <class C, class T> int In<C, T>::peek() {
  if (sentry ok{*this, true}) return -1;
  return got;
}
template <class C, class T> int Out<C, T>::flush() {
  if (sentry ok{*this, true}) return put;
  return -1;
}
template <class C> int n::In<C>::peek() {
  sentry ok{*this};
  return ok ? 3 : -1;
}

using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  In<char, int> in;
  Out<char, int> out;
  n::In<char> nin;
  checks.check("in-peek", bool(in.peek() == 10));
  checks.check("out-flush", bool(out.flush() == 20));
  checks.check("nin-peek", bool(nin.peek() == 3));
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}

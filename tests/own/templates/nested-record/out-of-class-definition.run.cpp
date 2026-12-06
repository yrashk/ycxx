// CHECKS: s-written n-value in-get
#include "../../coverage-checks.h"
// #1187: a member class of a class template defined outside it, `template <…> class O<…>::I { … };`
// ([temp.mem.class]). Each specialization's member class is instantiated from that definition when
// it must be complete ([temp.inst]/3), as basic_ostream<C, T>::sentry is.
// EXIT: 0
int flushes;

template <class C, class Tr> class Stream {
  bool good_ = true;
  int written_ = 0;

public:
  class sentry;
  bool good() const { return good_; }
  void flush() { ++flushes; }
  Stream& put(C c) {
    sentry s(*this);
    if (s) written_ += int(c);
    return *this;
  }
  int written() const { return written_; }
};

template <class C, class Tr>
class Stream<C, Tr>::sentry {
  bool ok_;
  Stream& os_;

public:
  explicit sentry(Stream& os) : ok_(os.good()), os_(os) {}
  ~sentry() { os_.flush(); }
  explicit operator bool() const { return ok_; }
  sentry(const sentry&) = delete;
  sentry& operator=(const sentry&) = delete;
};

// The issue's example, with the template parameter renamed in the definition.
template <class T> struct Box {
  struct Node { T value; Node* next; };
  class Iter;
};
template <class U> class Box<U>::Iter {
public:
  int k = 1;
  U u{};
};

// Members of the enclosing class and the template's parameters are in scope.
template <class T> struct Outer {
  struct Inner;
  static constexpr int base = 10;
};
template <class T> struct Outer<T>::Inner {
  T t;
  int get() const { return base + int(sizeof(T)); }
  static int twice(T v) { return int(v) * 2; }
};

using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  Stream<char, int> s;
  s.put('a').put(char(2));
  checks.fail_if("s-written", (s.written() != 99 || flushes != 2) ? true : false);
  Box<int>::Node n{3, nullptr};
  Box<int>::Iter i;
  checks.fail_if("n-value", (n.value + i.k - 4 + i.u != 0) ? true : false);
  Outer<long>::Inner in{5};
  checks.fail_if("in-get", (in.get() != 18 || Outer<short>::Inner::twice(4) != 8 || in.t != 5) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}

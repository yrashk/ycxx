// CHECKS: a-is-long-15 a-is-long-39 w-cap a-cap c-done f-done n-u-a
#include "../coverage-checks.h"
// #1747: an anonymous union in a class template is a member class of each specialization
// ([class.union.anon], [temp.inst]/3), as in libycxx's basic_string and common_iterator.
template <class C, int N> struct Buf {
  C* p;
  union { unsigned long cap_; C buf_[N]; };
  Buf() : p(buf_) { buf_[0] = C(); }
  bool is_long() const { return p != buf_; }
  void set_long(C* q, unsigned long c) { p = q; this->cap_ = c; }
  unsigned long cap() const { return is_long() ? cap_ : N - 1; }
};
template <class It, class Se> struct Common {
  union { It it_; Se sent_; };
  unsigned char index_;
  Common(It i) : it_(i), index_(0) {}
  Common(Se s, int) : sent_(s), index_(1) {}
  Common(const Common& o) : index_(o.index_) {
    if (index_ == 0) it_ = o.it_;
    else sent_ = o.sent_;
  }
  ~Common() {}
  bool done() const { return index_ == 1 || *it_ == 0; }
};
struct Sentinel { long tag; };
template <class T> struct Named {  // an unnamed union type of a named member, in a template
  union { T a; long b; } u;
};
using Coverage = ycxx_test::Checks<7>;

static int exercise(Coverage& checks) {
  Buf<char, 16> a;
  checks.fail_if("a-is-long-15", (a.is_long() || a.cap() != 15) ? true : false);
  char heap[40];
  a.set_long(heap, 39);
  checks.fail_if("a-is-long-39", (!a.is_long() || a.cap() != 39 || a.cap_ != 39) ? true : false);
  Buf<wchar_t, 4> w;
  checks.fail_if("w-cap", (w.cap() != 3 || sizeof(Buf<wchar_t, 4>) != 24 || sizeof(Buf<char, 16>) != 24) ? true : false);
  Buf<char, 16>* pa = &a;
  pa->cap_ = 7;
  checks.fail_if("a-cap", (a.cap() != 7) ? true : false);
  int xs[] = {1, 0};
  Common<int*, Sentinel> c(xs);
  Common<int*, Sentinel> d = c;
  if (checks.fail_if("c-done", (c.done() || d.it_ != xs) ? true : false))
    return 5;
  Common<int*, Sentinel> e(Sentinel{5}, 0);
  Common<int*, Sentinel> f = e;
  if (checks.fail_if("f-done", (!f.done() || f.sent_.tag != 5) ? true : false))
    return 6;
  Named<int> n;
  n.u.a = 2;
  checks.fail_if("n-u-a", (n.u.a != 2 || sizeof(Named<char>) != sizeof(long)) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}

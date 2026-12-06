// CHECKS: total c-value v-begin v-through-member sum-all q-owner-null zip deep d-t
#include "../coverage-checks.h"
// #340: a member class template of a class template ([temp.mem]/1), the form of libycxx's view
// iterators. Each specialization of the class has its own member template, whose
// specializations see both argument lists and the class's members ([temp.mem.class]).
template <class T> struct Box { T b; };
template <class T> struct tag { using type = T; };

template <class T>
class View {
  T value_;

  template <bool C> static constexpr auto category() { return tag<int>{}; }

public:
  // Declared first, defined later in the class.
  template <bool C> class It;

  template <bool C>
  class Sentinel {
    friend View;  // the class's injected-class-name ([temp.local]/1)
    friend Sentinel<!C>;
    int end_ = 0;
    constexpr explicit Sentinel(const View& v) : end_(int(v.value_)) {}

  public:
    Sentinel() = default;
    constexpr Sentinel(Sentinel<!C> other) requires C : end_(other.end_) {}
    template <bool D> friend constexpr bool operator==(const It<D>& i, const Sentinel& s) { return i.pos() == s.end_; }
  };

  template <bool C>
  class It : public Box<typename decltype(category<C>())::type> {
    friend View;
    friend It<!C>;
    int pos_ = 0;
    constexpr explicit It(int p) : pos_(p) {}

  public:
    It() = default;
    constexpr It(It<!C> other) requires C : pos_(other.pos_) {}
    constexpr int pos() const { return pos_; }
    constexpr int operator*() const { return C ? pos_ * 10 : pos_; }
    constexpr It& operator++() {
      ++pos_;
      return *this;
    }
    // A hidden friend of each specialization ([class.friend]/7).
    friend constexpr bool operator!=(const It& a, const It& b) { return a.pos_ != b.pos_; }
  };

  constexpr explicit View(T v) : value_(v) {}
  constexpr It<false> begin() const { return It<false>{0}; }
  constexpr It<true> cbegin() const { return It<true>{0}; }
  constexpr Sentinel<false> end() const { return Sentinel<false>{*this}; }
  int through_member() const { return It<true>{2}.pos_ + Sentinel<false>{*this}.end_; }
};

template <class T> struct Outer {
  template <class U> struct Pair {
    T t;
    U u;
    int sum() const { return int(t) + int(u); }
    Outer* owner = nullptr;  // the enclosing class's injected-class-name
  };
};

int sum_all(Outer<int>::Pair<char> p) { return p.sum(); }

// A variadic class: a sibling member template named in a static member function template.
template <class... Vs> struct Zip {
  template <bool C> struct It { int p; };
  template <bool C> struct Se {
    int e;
    template <bool O> static constexpr int distance(const It<O>& x, const Se& y) { return y.e - x.p; }
  };
};

// A default argument that uses the class's parameter, and a member template of a member template.
template <class T> struct Deep {
  template <class U, int N = sizeof(T)> struct M {
    static constexpr int n = N;
    template <class W> struct N2 { T t; U u; W w; };
  };
};

using Coverage = ycxx_test::Checks<9>;

static int exercise(Coverage& checks) {
  View<long> v{3};
  int total = 0;
  for (auto i = v.begin(); !(i == v.end()); ++i) total += *i;
  checks.fail_if("total", (total != 0 + 1 + 2) ? true : false);
  View<long>::It<true> c = v.begin();  // the converting constructor
  checks.fail_if("c-value", (*c != 0) ? true : false);
  View<long>::Sentinel<true> s = v.end();
  (void)s;
  checks.fail_if("v-begin", (!(v.begin() != ++v.begin())) ? true : false);
  checks.fail_if("v-through-member", (v.through_member() != 5) ? true : false);
  checks.fail_if("sum-all", (sum_all({2, '\x03'}) != 5) ? true : false);
  Outer<int>::Pair<long> q{1, 2, nullptr};
  checks.fail_if("q-owner-null", (q.owner != nullptr || q.sum() != 3) ? true : false);
  checks.fail_if("zip", (Zip<int, long>::Se<true>::distance(Zip<int, long>::It<false>{1}, Zip<int, long>::Se<true>{4}) != 3) ? true : false);
  checks.fail_if("deep", (Deep<int>::M<char>::n != 4) ? true : false);
  Deep<int>::M<long>::N2<char> d{1, 2, 3};
  checks.fail_if("d-t", (d.t + d.u + d.w != 6) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}

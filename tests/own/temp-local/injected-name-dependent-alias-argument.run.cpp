// CHECKS: parameter constructor member-class template-parameter
#include "../coverage-checks.h"
// #3733: the injected-class-name written as an argument of a member alias template of a
// dependent class (`typename Q::template n<C>`) names the class for a type parameter
// ([temp.local]/1). An instantiation substitutes that class with the rest of the type
// ([temp.dep.type], [temp.alias]/2, [temp.inst]), also in the signature of a member function
// template. The shape of libycxx's `packaged_task` state, whose allocator is
// `allocator_traits<A>::rebind_alloc<__task_state_impl>`.
// EXIT: 0

template <class T> struct box {
  int v;
};
template <class T> struct alloc {
  int id = 0;
  alloc() = default;
  explicit alloc(int i) : id(i) {}
  template <class U> alloc(const alloc<U>& o) : id(o.id) {}
};
template <class A> struct traits {
  template <class U> using rebind = box<U>;
  template <class U> using rebind_alloc = alloc<U>;
  template <template <class> class TT> using apply = TT<int>;
};

template <class X, class Y> constexpr bool same = false;
template <class X> constexpr bool same<X, X> = true;

template <class F> struct impl {
  using self = typename traits<F>::template rebind<impl>;
  template <class G> static int get(const self& a, G g) {
    self b = a;
    return b.v + g;
  }
};
static_assert(same<impl<int>::self, box<impl<int>>>);

template <class F, class A> struct state {
  using self_alloc = typename traits<A>::template rebind_alloc<state>;
  F f;
  self_alloc a;
  template <class G> state(const self_alloc& x, G&& g) : f(static_cast<G&&>(g)), a(x) {}
};

template <class T> struct outer {
  template <class U> struct inner {
    using self = typename traits<T>::template rebind<inner>;
    template <class G> static int get(const self& s, G) { return s.v; }
  };
};
static_assert(same<outer<int>::inner<char>::self, box<outer<int>::inner<char>>>);

// For a template template parameter the injected-class-name names the template.
template <class F> struct wrap {
  using applied = typename traits<F>::template apply<wrap>;
  template <class G> static int size(const applied&, G) { return sizeof(applied); }
  F f;
};
static_assert(same<wrap<char>::applied, wrap<int>>);

using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  box<impl<int>> a{7};
  checks.fail_if("parameter", impl<int>::get(a, 1) != 8);
  alloc<char> c(5);
  state<int, alloc<char>> s(c, 3);
  checks.fail_if("constructor", s.f != 3 || s.a.id != 5);
  box<outer<int>::inner<char>> n{4};
  checks.fail_if("member-class", outer<int>::inner<char>::get(n, 0) != 4);
  wrap<int> w{9};
  checks.fail_if("template-parameter", wrap<char>::size(w, 0) != sizeof(int));
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}

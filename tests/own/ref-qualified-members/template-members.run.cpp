// CHECKS: inherited-lvalue inherited-rvalue lvalue const-lvalue rvalue const-rvalue
// CHECKS: out-of-line-lvalue out-of-line-rvalue member-template-lvalue member-template-rvalue
// CHECKS: moved-this explicit-this-path nested-lvalue nested-rvalue rvalue-forwarding
// CHECKS: non-int-specialization out-of-line-member-template primary-class-template
// CHECKS: partial-specialization explicit-specialization dependent-forwarding
#include "../coverage-checks.h"
// [dcl.fct], [over.match.funcs], [temp.inst], [temp.mem.func]
// EXIT: 0
namespace fixture {
template <class T>
struct Wrap {
  T value{};

  const T& base() const& { return value; }
  T base() && { return static_cast<T&&>(value) + 100; }

  int select() & { return 1; }
  int select() const & { return 2; }
  int select() && { return 3; }
  int select() const && { return 4; }

  int outside() &;
  int outside() &&;

  template <class U>
  U convert() const& { return static_cast<U>(value); }
  template <class U>
  U convert() && { return static_cast<U>(value) + 10; }

  template <class U>
  U widen() &;
  template <class U>
  U widen() &&;

  int forward_self() & { return static_cast<Wrap&&>(*this).select(); }
  int this_self() && { return this->select(); }

  struct Inner {
    T held{};
    T get() const& { return held; }
    T get() && { return held + 1; }
  };
};

template <class T>
int Wrap<T>::outside() & { return static_cast<int>(value) + 20; }
template <class T>
int Wrap<T>::outside() && { return static_cast<int>(value) + 30; }

template <class T>
template <class U>
U Wrap<T>::widen() & { return static_cast<U>(value) + 40; }
template <class T>
template <class U>
U Wrap<T>::widen() && { return static_cast<U>(value) + 50; }

template <class T>
struct Spec {
  int f() & { return 1; }
  int f() && { return 2; }
};
template <class T>
struct Spec<T*> {
  int f() & { return 3; }
  int f() && { return 4; }
};
template <>
struct Spec<char> {
  int f() & { return 5; }
  int f() && { return 6; }
};

template <class T>
int forward_call(T&& object) { return static_cast<T&&>(object).f(); }

template <class T>
int take_rvalue(T object) { return static_cast<T&&>(object).select(); }
}

using Coverage = ycxx_test::Checks<21>;

int exercise(Coverage& checks) {
  using fixture::Wrap;
  Wrap<int> plain{5};
  const Wrap<int> constant{6};
  checks.check("inherited-lvalue", !(plain.base() != 5));
  checks.check("inherited-rvalue", !(Wrap<int>{7}.base() != 107));
  checks.check("lvalue", !(plain.select() != 1));
  checks.check("const-lvalue", !(constant.select() != 2));
  checks.check("rvalue", !(Wrap<int>{}.select() != 3));
  checks.check("const-rvalue", !(static_cast<const Wrap<int>&&>(constant).select() != 4));
  checks.check("out-of-line-lvalue", !(plain.outside() != 25));
  checks.check("out-of-line-rvalue", !(Wrap<int>{1}.outside() != 31));
  checks.check("member-template-lvalue", !(plain.convert<long>() != 5));
  checks.check("member-template-rvalue", !(Wrap<int>{2}.convert<long>() != 12));
  checks.check("moved-this", !(plain.forward_self() != 3));
  checks.check("explicit-this-path", !(Wrap<int>{}.this_self() != 1));
  Wrap<int>::Inner inner{8};
  checks.check("nested-lvalue", !(inner.get() != 8));
  checks.check("nested-rvalue", !(Wrap<int>::Inner{9}.get() != 10));
  checks.check("rvalue-forwarding", !(fixture::take_rvalue(plain) != 3));
  Wrap<long> wide{3};
  checks.check("non-int-specialization", !(wide.base() != 3 || Wrap<long>{3}.base() != 103));
  checks.check("out-of-line-member-template", !(plain.widen<long>() != 45 || Wrap<int>{1}.widen<long>() != 51));
  fixture::Spec<int> primary;
  fixture::Spec<int*> partial;
  fixture::Spec<char> explicit_;
  checks.check("primary-class-template", !(primary.f() != 1 || fixture::Spec<int>{}.f() != 2));
  checks.check("partial-specialization", !(partial.f() != 3 || fixture::Spec<int*>{}.f() != 4));
  checks.check("explicit-specialization", !(explicit_.f() != 5 || fixture::Spec<char>{}.f() != 6));
  checks.check("dependent-forwarding", !(fixture::forward_call(primary) != 1 || fixture::forward_call(fixture::Spec<int>{}) != 2));
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}

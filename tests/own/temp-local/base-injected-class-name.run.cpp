// CHECKS: d-self-v der-v der-make der-trailing der-out-of-line der-local-class-test dt-out
// CHECKS: dt-out-qual
#include "../coverage-checks.h"
// #1590: [temp.local]/1, [class.pre]/2, [class.member.lookup], [class.base.init]/2:
// A derived class inherits a nondependent base class template specialization's injected-class-name
// as a type (without `<`) and as a template-name (with `<` or as a template template argument).

template <class T>
struct B {
  T v{};
  constexpr B() = default;
  constexpr B(T x) : v(x) {}
};

// Issue #1590 reproducer.
struct D : B<int> {
  B self;
};
static_assert(__is_same(decltype(D{}.self), B<int>));

namespace N {
template <class T>
struct Box {
  enum E { e0 = 5 };
  T v{};
  constexpr Box() = default;
  constexpr Box(T x) : v(x) {}
};

template <class T>
struct Gen {
  T v{};
};
template <>
struct Gen<double> {
  int tag = 7;
};
template <class T>
struct Gen<T*> {
  int tag = 9;
};

template <class T>
struct Ctad {
  T v{};
  constexpr Ctad() = default;
  constexpr Ctad(T x) : v(x) {}
};
}  // namespace N

template <class T>
struct Id {
  using type = T;
};

template <template <class> class TT>
struct TakeTT {
  using type = TT<long>;
};

struct Derived : N::Box<int> {
  using Alias = Box;
  typedef Box TypedefBox;
  Box member{11};
  Box<long> other{22};
  struct Box* elab_ptr = nullptr;
  friend Box;
  friend struct Box;

  constexpr Derived() : Box(42), member(11) {}
  constexpr Box make(Box a = Box(3)) const noexcept(sizeof(Box) == sizeof(int)) {
    Box local(a.v + 1);
    auto lam = [&]() -> Box { return Box{local.v + 2}; };
    return lam();
  }
  constexpr auto trailing() -> Box { return Box(7); }
  Box out_of_line();

  struct Inner : Box {
    Box m{5};
  };

  int local_class_test() {
    struct Local : Box {
      Box m;
      Local() : Box(0), m(6) {}
    };
    struct LocalNoInherit {
      Box a;
      Box<double> b;
      LocalNoInherit() : a(2), b(3.0) {}
      using U = TakeTT<Box>::type;
      static_assert(__is_same(U, N::Box<long>));
    };
    Local l;
    LocalNoInherit n;
    return l.m.v + n.a.v - 2;
  }

  using IdBox = Id<Box>::type;
  using TTBox = TakeTT<Box>::type;
};
Derived::Box Derived::out_of_line() { return Box(9); }

static_assert(__is_same(Derived::Alias, N::Box<int>));
static_assert(__is_same(Derived::TypedefBox, N::Box<int>));
static_assert(__is_same(Derived::Box, N::Box<int>));
static_assert(__is_same(struct Derived::Box, N::Box<int>));
static_assert(__is_same(Derived::IdBox, N::Box<int>));
static_assert(__is_same(Derived::TTBox, N::Box<long>));
static_assert(__is_same(Id<Derived::Box>::type, N::Box<int>));
static_assert(__is_same(TakeTT<Derived::Box>::type, N::Box<long>));
static_assert(Derived::Box::e0 == 5);

// Qualified functional conversion D::Box(5) and D::Box{5}.
constexpr int qual_conv() {
  auto a = Derived::Box(5);
  auto b = Derived::Box{6};
  return a.v + b.v;
}
static_assert(qual_conv() == 11);

// Class template with nondependent base + out-of-class template member definitions.
template <class T>
struct Dep {};

template <class T>
struct DT : N::Box<int> {
  Box m;
  Box<T> other;
  DT() : Box(0), m(1), other() {}
  Box out();
  typename DT<T>::Box out_qual();
  void take_qual(typename DT<T>::Box);
};
template <class T>
typename DT<T>::Box DT<T>::out() {
  return Box(13);
}
template <class T>
typename DT<T>::Box DT<T>::out_qual() {
  return Box(14);
}
template <class T>
void DT<T>::take_qual(typename DT<T>::Box) {}
static_assert(__is_same(DT<long>::Box, N::Box<int>));
static_assert(__is_same(struct DT<long>::Box, N::Box<int>));

template <class T>
struct DTDep : N::Box<int>, Dep<T> {
  using Alias = Box;
  Box m{1};
  Box<T> other{};
};
static_assert(__is_same(DTDep<long>::Alias, N::Box<int>));

// [temp.local]/7: nondependent base injected-class-name hides template parameter.
template <class Box>
struct THide : N::Box<int> {
  using First = Box;
  using Second = Box<long>;
  Box b{4};
  Box<long> c{5};
};
static_assert(__is_same(THide<double>::First, N::Box<int>));
static_assert(__is_same(THide<double>::Second, N::Box<long>));

// Indirect bases (including through a concrete specialization of a dependent-base template).
template <class T>
struct Through : N::Box<T> {};
struct Indirect : Through<int> {
  using Alias = Box;
  Box m{2};
};
static_assert(__is_same(Indirect::Alias, N::Box<int>));

// Explicit and partial specializations as bases.
struct FromExpl : N::Gen<double> {
  using Alias = Gen;
  Gen m;
};
struct FromPart : N::Gen<int*> {
  using Alias = Gen;
  Gen m;
};
static_assert(__is_same(FromExpl::Alias, N::Gen<double>));
static_assert(__is_same(FromPart::Alias, N::Gen<int*>));

// Virtual diamond & mixed-access paths.
struct VL : virtual N::Box<int> {};
struct VR : virtual N::Box<int> {};
struct VDiamond : VL, VR {
  using Alias = Box;
  Box m{3};
};
static_assert(__is_same(VDiamond::Alias, N::Box<int>));

// Two distinct specializations of the same template: `Box<double>` still names the template N::Box.
struct SameTemplateBases : N::Box<int>, N::Box<long> {
  using OkType = Box<double>;
  Box<double> ok{2.5};
};
static_assert(__is_same(SameTemplateBases::OkType, N::Box<double>));

struct PrivBase : private N::Box<int> {
  using Alias = Box;
  Box ok_in_priv{1};
};
static_assert(__is_same(PrivBase::Alias, N::Box<int>));

struct PubBase : public N::Box<int> {};
struct Mixed : PrivBase, PubBase {
  using Alias = Box;
  Box ok_via_pub{2};
};
static_assert(__is_same(Mixed::Alias, N::Box<int>));

struct ProtBase : protected N::Box<int> {};
struct ProtDer : ProtBase {
  using Alias = Box;
  Box ok_in_prot{3};
};
static_assert(__is_same(ProtDer::Alias, N::Box<int>));

// CTAD suppression: Ctad(3.5) constructs N::Ctad<int>, not N::Ctad<double>.
struct NoCtad : N::Ctad<int> {
  static constexpr auto make() { return Ctad(3.5); }
};
static_assert(__is_same(decltype(NoCtad::make()), N::Ctad<int>));

// Static constexpr member initializers: distinct name sees base injected-class-name (size 8),
// same-named static member hides it (size 4), elaborated `struct Box` bypasses hiding (size 8).
struct StaticInit : N::Box<double> {
  static constexpr int base_size = sizeof(Box);
  static constexpr int Box = sizeof(Box);
  static constexpr int elab_size = sizeof(struct Box);
};
static_assert(StaticInit::base_size == sizeof(N::Box<double>));
static_assert(StaticInit::Box == sizeof(int));
static_assert(StaticInit::elab_size == sizeof(N::Box<double>));

// Hiding by data member in derived, while elaborated `struct Box` still finds base injected-class-name.
struct HiddenByField : N::Box<int> {
  int Box = 17;
  struct Box* ptr = nullptr;
};
static_assert(__is_same(decltype(HiddenByField{}.ptr), N::Box<int>*));

// Hiding by local alias in derived.
struct HiddenByAlias : N::Box<int> {
  using Box = double;
  Box d = 1.5;
};
static_assert(__is_same(decltype(HiddenByAlias{}.d), double));

using Coverage = ycxx_test::Checks<8>;

static int exercise(Coverage& checks) {
  D d;
  d.self.v = 3;
  Derived der;
  DT<long> dt;
  checks.fail_if("d-self-v", (d.self.v != 3) ? true : false);
  checks.fail_if("der-v", (der.v != 42) ? true : false);
  checks.fail_if("der-make", (der.make().v != 6) ? true : false);
  checks.fail_if("der-trailing", (der.trailing().v != 7) ? true : false);
  checks.fail_if("der-out-of-line", (der.out_of_line().v != 9) ? true : false);
  checks.fail_if("der-local-class-test", (der.local_class_test() != 6) ? true : false);
  checks.fail_if("dt-out", (dt.out().v != 13) ? true : false);
  checks.fail_if("dt-out-qual", (dt.out_qual().v != 14) ? true : false);
  dt.take_qual(N::Box<int>(1));
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}

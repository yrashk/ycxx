// #1590: [temp.local]/1, [class.member.lookup], [class.access.base]/5, [dcl.type.elab]/2:
// Error cases for inherited base class template specialization injected-class-names.

namespace N {
template <class T>
struct B {
  T v{};
  constexpr B() = default;
  constexpr B(T x) : v(x) {}
};
}  // namespace N

namespace M {
template <class T>
struct B {
  T v{};
};

template <class T>
struct MB {
  T MB{};
};
}  // namespace M

// 1. Ambiguous specializations of the same template.
struct AmbSpec : N::B<int>, N::B<double> {
  B x;  //! error
};

// 2. Ambiguous specializations from different namespaces.
struct AmbNs : N::B<int>, M::B<int> {
  B x;  //! error
};

// 3. Mixed non-type member and base injected-class-name.
struct LeftVal {
  int B = 0;
};
struct RightBase : N::B<int> {};
struct AmbVal : LeftVal, RightBase {
  B x;  //! error
};

// 4. Private base access through intermediate class.
struct Priv : private N::B<int> {};
struct DerPriv : Priv {
  B x;  //! error
  DerPriv() : B(1) {}  //! error
};

// 5. Base class with same-named data member hides its own injected-class-name in ordinary lookup.
struct DerMB : M::MB<int> {
  void f() {
    MB* p = nullptr;  //! error
  }
};

// 6. Dependent base is not searched by unqualified lookup.
template <class T>
struct DepBase : N::B<T> {
  B x;  //! error
};
DepBase<int> dep_inst;

// 7. Elaborated-type-specifier cannot name a typedef, and class-key must match.
struct BaseAlias {
  using B = N::B<int>;
};
struct ElabAlias : BaseAlias {
  struct B* p;  //! error
};

struct ElabUnion : N::B<int> {
  union B* p;  //! error
};

// 8. Same-named data member in class template hides its own injected-class-name.
template <class T>
struct TFieldSameName {
  int TFieldSameName = 0;
  void f() {
    TFieldSameName* q = nullptr;  //! error
  }
};
void use_tfield() {
  TFieldSameName<int> t;
  t.f();
}

// 9. Qualified naming class's own injected-class-name is the constructor, not a type.
void ctor_not_type() {
  N::B<int>::B x;  //! error
}

// 10. Private base injected-class-name used as template-name.
struct DerPrivTempl : Priv {
  B<double> m;  //! error
};

// 11. Ambiguous different class templates used as template-name.
struct AmbDiffTempl : M::B<int>, N::B<int> {
  B<double> m;  //! error
};

// 12. Ambiguous member alias template vs base injected-class-name.
struct BaseAliasTempl {
  template <class T>
  using B = T*;
};
struct AmbAliasTempl : BaseAliasTempl, N::B<int> {
  void f() {
    auto a = B<double>{};  //! error
  }
};

// 13. Static constexpr member hides base injected-class-name in its own initializer.
struct StaticHideInit : N::B<int> {
  static constexpr int B = B(7).v;  //! error
};

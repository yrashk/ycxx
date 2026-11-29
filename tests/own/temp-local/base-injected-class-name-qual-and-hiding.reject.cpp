// #1590: [temp.local]/1, [class.member.lookup], [class.access.base]/5:
// Qualified member lookup through private/ambiguous base injected-class-names,
// enclosing non-template hiding in nested/local classes, and mixed alias/injected TakeTT<B>.

namespace Q {
template <class T>
struct B {
  enum E { e0 = 5 };
  static constexpr int s = 7;
};
}  // namespace Q

struct PrivQ : private Q::B<int> {};
struct DerPrivQ : PrivQ {
  using T = B::E;  //! error
  int f() { return B::e0 + DerPrivQ::B::e0 + B::s + DerPrivQ::B::s; }  //! error
};

struct AmbQ : Q::B<int>, Q::B<long> {
  using T = B::E;  //! error
  int f() { return B::e0 + B::s; }  //! error
};

// Enclosing class non-template member hides outer namespace template in nested/local classes.
template <class T>
struct B {
  int global_tag = 1;
};
template <template <class> class TT>
struct TakeTT {
  using type = TT<double>;
};
struct EnclosingHide : Q::B<int> {
  static constexpr int B = 1;
  struct Inner {
    B<double> x;  //! error
    using U = TakeTT<B>::type;  //! error
  };
  void f() {
    struct Local {
      B<double> x;  //! error
      using U = TakeTT<B>::type;  //! error
    };
  }
};

// Mixed inherited alias and base injected-class-name cannot be passed as a template template argument.
struct BaseAlias {
  using B = Q::B<int>;
};
struct MixedAliasInjected : BaseAlias, Q::B<int> {
  using U = TakeTT<B>::type;  //! error
};

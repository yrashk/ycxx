// [dcl.init.aggr]/6: an omitted reference element without a default member initializer is ill-formed.
struct Lvalue {
  int& member;
};

struct ConstLvalue {
  const int& member;
};

struct Rvalue {
  int&& member;
};

void reject_omitted_references() {
  Lvalue lvalue{}; //! error
  ConstLvalue const_lvalue{}; //! error
  Rvalue rvalue{}; //! error
}

using Unevaluated = decltype(Lvalue{}.member); //! error

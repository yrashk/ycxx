// XFAIL: gcc,clang A braced list selects the introduced scalar overload. Native braced assignment overload ranking is tracked in #329.
struct Base {
  long& operator=(int);
};

struct Derived : Base {
  using Base::operator=;
  Derived& operator=(const Derived&) = default;
};

void reset(Derived& object) {
  static_assert(__is_same(decltype(object = Derived{}), Derived&));
  object = {}; //! error
}

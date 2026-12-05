// #2396, [expr.const.cast]/3,4, [dcl.type.cv]/4: class and array reference casts keep the
// rules for scalars: the same class or array type up to cv-qualifiers, an lvalue for `T&`, and
// no constant-expression write to a const object.
struct Base { int v; };
struct Derived : Base {};
struct Other { int v; };

void invalid(const Base& base, const Derived& derived, const int (&array)[2]) {
  (void)const_cast<Derived&>(base); //! error
  (void)const_cast<Base&>(derived); //! error
  (void)const_cast<Other&>(base); //! error
  (void)const_cast<Base&>(Base{}); //! error
  (void)const_cast<int(&)[3]>(array); //! error
  (void)const_cast<long(&)[2]>(array); //! error
}

constexpr bool write_const_class() {
  const Base object{1};
  const_cast<Base&>(object).v = 2; //! error[gcc]
  return true;
}
static_assert(write_const_class()); //! error

constexpr bool write_const_array() {
  const int values[2] = {1, 2};
  const_cast<int(&)[2]>(values)[0] = 3; //! error[gcc]
  return true;
}
static_assert(write_const_array()); //! error

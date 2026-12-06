// [class.abstract]/3, [conv.lval]/3.2: a potentially-evaluated abstract class argument that the
// ellipsis matches would be copied into an object of that class, so it stays ill-formed, in a
// template's instantiation as well. GCC 16 ("cannot construct an object of abstract type") and
// Clang 23 ("allocating an object of abstract class type") reject both. Unevaluated operands
// accept it (unevaluated-abstract.accept.cpp, #2821).
struct Abs { virtual void f() = 0; };
struct C : Abs { void f() override {} };
char test(...);

int pass(Abs& a) { return test(a); }  //! error
template <class T> int pass_template(T& a) { return test(a); }  //! error
int run() {
  C c;
  return pass_template<Abs>(c);
}

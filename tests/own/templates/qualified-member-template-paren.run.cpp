// A parenthesized member template-id of a dependent class is an expression, not a cast's type-id,
// outside template arguments ([temp.res.general]/4, [dcl.ambig.res], #1815).
struct A {
  template <class U> static constexpr bool b = true;
  template <class U> static constexpr int w = 5;
};
template <class T> bool f(bool x) { return (T::template b<int>) && x; }
template <class T> int g() { return (T::template w<int>) * 2; }
template <class T> int h(int x) { return (T::template w<int>) * x; }
int main() { return f<A>(true) && g<A>() == 10 && h<A>(3) == 15 ? 0 : 1; }

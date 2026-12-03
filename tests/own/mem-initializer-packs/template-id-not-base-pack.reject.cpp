// #1267: each element of a template-id mem-initializer expansion names a direct base in its
// instantiation ([class.base.init]/2); `M<Ts>` names none of `L<Ts>...`.
template <class T> struct L { L(int) {} };
template <class T> struct M { M(int) {} };
template <class... Ts> struct S : L<Ts>... {
  S() : M<Ts>(0)... {} //! error
};
S<int> s;
int main() { return 0; }

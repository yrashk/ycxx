// Where a constructor's placeholder parameter makes no usable template ([dcl.fct]/22,
// [temp.mem]/2).
template <class T, class U> concept Same = __is_same(T, U);
struct S {
  S(Same<int> auto) {}
};
S wrong(1.0);  //! error
int main() {
  struct Local {
    Local(auto) {}  //! error
  };
}

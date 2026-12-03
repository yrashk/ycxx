// #312: `this auto&& self`, an abbreviated member function template ([dcl.fct]/22) whose
// explicit object parameter deduces from the object expression.
// XFAIL: ycxx abbreviated member function templates are not supported yet (#286)
// EXIT: 0
struct S {
  int v = 1;
  int get(this auto&& self) { return self.v + 10; }
};
int main() { S s; const S cs; return s.get() + cs.get() + S{}.get() == 33 ? 0 : 1; }

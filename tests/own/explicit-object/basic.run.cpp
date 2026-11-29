// #312: explicit object member functions ([dcl.fct]/6). The object expression is the first
// argument ([over.match.funcs.general]/4, [expr.call]/7), by reference or by value; the function
// has no `this`, and `&S::f` is an ordinary pointer to function ([expr.unary.op]/3).
// EXIT: 0
struct S {
  int v = 2;
  int get(this const S& self) { return self.v; }
  int bump(this S& self, int by) { return self.v += by; }
  int copy(this S self) { return ++self.v; }  // a copy: the object is unchanged
  int moved(this S&& self) { return self.v * 10; }
  int twice(this const S& self) { return self.get() * 2; }  // a call through the parameter
  int implicit() const { return get() + 1; }  // `(*this).get()` ([class.mfct.non.static]/2)
  int operator+(this const S& a, int b) { return a.v + b; }
  int operator-(this const S& a) { return -a.v; }
  int operator()(this const S& self, int x) { return self.v * x; }
  int outside(this const S& self, int x);
};
int S::outside(this const S& self, int x) { return self.v - x; }

struct D : S {};  // `this const S&` binds a derived object to its base

int (*get_pointer)(const S&) = &S::get;
int (*outside_pointer)(const S&, int) = &S::outside;

int main() {
  S s;
  const S cs;
  S* p = &s;
  if (s.get() != 2 || cs.get() != 2 || p->get() != 2 || S{}.get() != 2) return 1;
  if (s.bump(3) != 5 || s.v != 5 || p->bump(1) != 6) return 2;
  if (s.copy() != 7 || s.v != 6) return 3;
  if (S{}.moved() != 20 || static_cast<S&&>(s).moved() != 60) return 4;
  if (s.twice() != 12 || s.implicit() != 7) return 5;
  if (s + 1 != 7 || -s != -6 || s(2) != 12) return 6;
  if (s.outside(1) != 5 || get_pointer(s) != 6 || outside_pointer(cs, 2) != 0) return 7;
  D d;
  if (d.get() != 2 || d.outside(2) != 0) return 8;
  return 0;
}

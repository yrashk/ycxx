// #2352 [dcl.init.ref]/5.1.2, /5.3.2, [over.match.ref]: a reference to a type that is not
// reference-related to the initializer's class binds to the result of the conversion function
// selected for it, when that result is reference-compatible: the object the function refers to,
// with no temporary. [over.ics.ref]/1: an argument binds the same way.
// EXIT: 0
int g = 42, spare;
long other = 7;

struct Ref { operator const int&() const { return g; } };
struct Mutable { operator int&() { return g; } };
struct Moving { operator int&&() { return static_cast<int&&>(g); } };
// The implicit object parameter selects the candidate ([over.match.best.general]/2).
struct Both {
  operator const int&() { return g; }
  operator int&() const { return spare; }
};
struct Base { int value; };
struct Derived : Base {} derived;
struct ToDerived { operator Derived&() { return derived; } };
// A candidate's result must be reference-compatible: a long lvalue is converted instead.
struct ToLong { operator long&() { return other; } };

int take(int& r) { return &r == &g ? 0 : 1; }

const int& from_local() { Ref r; return r; }
const int& from_prvalue() { return Ref{}; }
const int& from_parameter(Ref r) { return r; }
int& from_mutable() { Mutable m; return m; }
const int& from_xvalue() { return Moving{}; }

int main() {
  int fails = 0;
  if (&from_local() != &g) fails |= 1;
  if (&from_prvalue() != &g) fails |= 2;
  if (&from_parameter(Ref{}) != &g) fails |= 4;
  if (&from_mutable() != &g) fails |= 8;
  if (&from_xvalue() != &g) fails |= 16;
  const int& local = Ref{};
  if (&local != &g) fails |= 32;
  Mutable m;
  int& lvalue = m;
  lvalue = 43;
  if (g != 43) fails |= 64;
  int&& xvalue = Moving{};
  if (&xvalue != &g) fails |= 128;
  Both both;
  const int& selected = both;
  if (&selected != &g) fails |= 256;
  ToDerived to_derived;
  Base& base = to_derived;
  if (&base != &derived) fails |= 512;
  ToLong to_long;
  const int& converted = to_long;
  if (&converted == &g || converted != 7) fails |= 1024;
  if (take(m) != 0) fails |= 2048;
  return fails;
}

// #2352 [stmt.return]/6: a returned reference that the conversion function's result does not
// bind directly binds to a temporary ([dcl.init.ref]/5.3.2, /5.4.1).
int g = 42;
struct Value { operator int() const { return g; } };
struct Ref { operator const int&() const { return g; } };

const int& from_value() {
  Value v;
  return v; //! error
}

const int& from_value_prvalue() {
  return Value{}; //! error
}

const long& converted() {
  Ref r;
  return r; //! error
}

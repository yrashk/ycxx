// #1770: a conversion-function-id names the conversion function whose conversion-type-id denotes
// the same type ([class.conv.fct]); a member access needs a class object ([expr.ref]).
struct Number { operator int() const { return 7; } };
int main() {
  Number n;
  int i = 0;
  (void)n.operator double(); //! error
  (void)i.operator int(); //! error
  return 0;
}

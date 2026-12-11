// #3215: a deleted postfix operator selected by overload resolution makes the expression
// ill-formed ([over.match.oper]/3, [dcl.fct.def.delete]).
struct D {
  D operator--(int) = delete;
};
void f(D x) { x--; } //! error

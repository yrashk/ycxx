// [expr.ref]. An unevaluated member access requires a valid name.
union Port { int data; };
extern volatile union Port input;
using Signal = decltype(&input.signal);
//! error@4:32

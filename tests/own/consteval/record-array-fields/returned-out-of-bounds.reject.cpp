// [expr.const], [expr.add]: reading past a returned record's array field is not a constant
// expression (#1140).
struct S { int m[2]; };
constexpr S f() { S s{}; return s; }
constexpr int bad = f().m[2];  //! error

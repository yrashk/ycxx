// N3220 6.7.3.2 and 6.7.3.4. Completion after the field is too late.
union Value;
struct Expr {
    union Value value;
};
union Value { int number; };
//! error[ycxx]@4:5
//! error[gcc]@4:17
//! error[clang]@4:17

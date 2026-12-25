// N3220 6.2.3 and 6.7.3.4. Both kinds of tag inhabit the same name space.
struct Value { int number; };
struct Expr {
    union Value value;
};
//! error[ycxx]@4:11
//! error[gcc]@4:11
//! error[gcc]@4:17
//! error[clang]@4:5

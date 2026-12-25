// N3220 6.2.3 and 6.7.3.4. The visible tag denotes a union.
union Pair { int number; };
union Value {
    struct Pair pair;
};
//! error[ycxx]@4:12
//! error[gcc]@4:12
//! error[gcc]@4:17
//! error[clang]@4:5

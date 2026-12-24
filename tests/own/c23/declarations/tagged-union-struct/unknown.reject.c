// N3220 6.7.3.2 and 6.7.3.4. A newly introduced tag lacks a complete definition.
union Value {
    struct Missing field;
};
//! error[ycxx]@3:5
//! error[gcc]@3:20
//! error[clang]@3:20

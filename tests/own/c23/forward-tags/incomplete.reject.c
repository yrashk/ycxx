// N3096 6.7.2.1p3 and 6.7.2.3p5,11. A forward declaration does not complete the member type.
struct Unit;
struct Pack {
    struct Unit item;
};
struct Unit { int count; };
//! error[gcc]@4:17
//! error[clang]@4:17
//! error[ycxx]@4:5

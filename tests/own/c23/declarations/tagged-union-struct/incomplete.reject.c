// N3220 6.7.3.2. A forward declaration does not establish the member size.
struct Pair;
union Value {
    struct Pair pair;
};
//! error[ycxx]@4:5
//! error[gcc]@4:17
//! error[clang]@4:17

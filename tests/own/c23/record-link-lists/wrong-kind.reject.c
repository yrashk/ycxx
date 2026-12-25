// N3220 6.7.3.4. The existing tag names an enumeration.
enum Target { Ready };
struct Pair {
    struct Target *first, *last;
};
//! error[ycxx]@4:12
//! error[gcc]@4:12
//! error[clang]@4:5

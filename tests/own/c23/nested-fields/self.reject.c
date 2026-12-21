// N3220 6.7.3.2p3 and 6.7.3.4p5. The containing type is still incomplete.
struct Nest {
    struct Nest inner;
};
//! error[gcc]@3:17
//! error[clang]@3:17
//! error[ycxx]@3:5

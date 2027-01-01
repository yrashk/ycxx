// N3096 6.7.5 and N3220 6.7.6. A nonzero request must be a valid alignment.
struct State {
    alignas(3) int count;
};
//! error[ycxx]@3:13
//! error[gcc]@3:5
//! error[clang]@3:5

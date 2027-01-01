// N3096 6.7.5 and N3220 6.7.6. The requested alignment would weaken int.
struct State {
    alignas(2) int count;
};
//! error[ycxx]@3:5
//! error[gcc]@3:20
//! error[clang]@3:5

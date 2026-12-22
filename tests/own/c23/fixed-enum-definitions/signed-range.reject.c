// N3096 6.7.2.2p3. A negative initializer must also meet the lower bound.
enum Band : signed char {
    low = -129
};
//! error[ycxx]@3:11
//! error[gcc]@3:11
//! error[clang]@3:5

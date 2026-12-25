// N3096 6.7.2.2p3. The integer two is outside the range of bool.
enum Switch : bool {
    bad = 2
};
//! error[ycxx]@3:11
//! error[gcc]@3:11
//! error[clang]@3:5

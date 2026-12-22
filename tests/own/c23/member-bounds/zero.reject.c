// N3220 6.7.7.3p1. The constant expression evaluates to zero.
struct Row {
    int items[7 - 7];
};
//! error[gcc]@3:9
//! error[clang]@3:15
//! error[ycxx]@3:15

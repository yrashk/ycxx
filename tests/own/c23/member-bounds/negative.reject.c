// N3220 6.7.7.3p1. The constant expression evaluates to a negative value.
struct Row {
    int items[2 - 5];
};
//! error[gcc]@3:9
//! error[clang]@3:15
//! error[ycxx]@3:15

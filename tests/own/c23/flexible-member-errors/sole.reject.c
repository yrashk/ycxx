// N3096 6.7.2.1p3. This structure lacks another named member.
// FLAGS: -pedantic-errors
struct Row {
    int a[];
};
//! error[gcc]@4:9
//! error[clang]@4:9
//! error[ycxx]@4:10

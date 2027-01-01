// N3096 6.7.2.1p3. The flexible member must be last.
// FLAGS: -pedantic-errors
struct Row {
    int count;
    int a[];
    int tail;
};
//! error[gcc]@5:9
//! error[clang]@5:9
//! error[ycxx]@5:10

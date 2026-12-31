// N3096 6.7.6.2. The element type must be complete at the declaration.
struct Row;
struct Page {
    int count;
    struct Row rows[];
};
//! error[ycxx]@5:5
//! error[gcc]@5:16
//! error[clang]@5:20

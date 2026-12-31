// N3096 6.7.2.1p3. A structure with a flexible tail cannot be an array element.
// FLAGS: -pedantic-errors
struct Frame { int length; char text[]; };
struct Wrapper {
    struct Frame entries[2];
};
//! error[ycxx]@5:5
//! error[gcc]@5:18
//! error[clang]@5:25

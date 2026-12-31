// [class.mem] and [dcl.array]. A non-static data member needs a complete type.
// FLAGS: -pedantic-errors
struct Frame {
    int length;
    char text[];
};
//! error[ycxx]@5:10
//! error[gcc]@5:10
//! error[clang]@5:10

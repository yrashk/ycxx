// N3096 6.7.2.1p3. A structure with a flexible tail cannot be a structure member.
// FLAGS: -pedantic-errors
struct Frame { int length; char text[]; };
struct Wrapper {
    int tag;
    struct Frame entry;
};
//! error[ycxx]@6:5
//! error[gcc]@6:18
//! error[clang]@6:18

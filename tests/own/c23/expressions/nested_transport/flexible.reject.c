// FLAGS: -pedantic-errors
// N3096 6.7.2.1p3. The union inherits the containment restriction of the flexible arm.
struct Text { int length; char data[]; };
union Value { int code; struct Text text; };
struct Entry {
    union Value payload;
};
//! error[ycxx]@6:5
//! error[gcc]@6:17
//! error[clang]@6:17

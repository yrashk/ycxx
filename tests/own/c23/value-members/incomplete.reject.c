// N3220 6.7.3.2p3 and 6.7.3.4p5. Completion after the field declaration is too late.
typedef struct Block Storage;
struct Buffer {
    Storage content;
};
struct Block { int items[2]; };
//! error[gcc]@4:13
//! error[clang]@4:13
//! error[ycxx]@4:5

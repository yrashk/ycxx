// N3096 6.7.2.1p3. The union arm needs a complete record at the point of use.
struct Future;
union Message {
    struct Future detail;
    int code;
};
struct Future { int a; int b; };
//! error[ycxx]@4:5
//! error[gcc]@4:19
//! error[clang]@4:19

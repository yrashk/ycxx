// N3096 6.7.2.1p3. A flexible array must be last.
struct Misplaced {
    int length;
    char bytes[];
    int checksum;
};
//! error[ycxx]@4:15
//! error[gcc]@4:10
//! error[clang]@4:10

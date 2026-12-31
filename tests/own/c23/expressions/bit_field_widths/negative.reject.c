// N3096 6.7.2.1p4. An unnamed width must also be nonnegative.
enum { Gap = 2 };
struct Entry {
    int first;
    unsigned int : Gap - 3;
    int last;
};
//! error[ycxx]@5:20
//! error[gcc]@5:5
//! error[clang]@5:5

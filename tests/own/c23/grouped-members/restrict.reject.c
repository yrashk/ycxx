// N3096 6.7.3. A function is not an object type.
struct Handler {
    int (*restrict run)(int);
};
//! error[ycxx]@3:11
//! error[gcc]@3:5
//! error[clang]@3:10

// N3096 6.7.2.1p4. A width that evaluates to zero requires an unnamed field.
enum { Limit = 7 };
struct Entry {
    unsigned int code : Limit - 7;
};
//! error[ycxx]@4:25
//! error[gcc]@4:18
//! error[clang]@4:18

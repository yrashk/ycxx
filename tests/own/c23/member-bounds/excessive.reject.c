// N3220 6.6p8 and 6.7.7.3. The array's byte size exceeds the supported targets' size_t range.
struct Row {
    int items[1ULL << 63];
};
//! error[gcc]@3:9
//! error[clang]@3:15
//! error[ycxx]@3:15

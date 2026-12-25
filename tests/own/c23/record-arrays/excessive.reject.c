// N3220 6.2.5p25 and 6.7.7.3. The array byte count exceeds the supported targets' size_t range.
typedef struct { int id; char flag; } Item;
struct List {
    Item items[1ULL << 62];
};
//! error[gcc]@4:10
//! error[clang]@4:16
//! error[ycxx]@4:16

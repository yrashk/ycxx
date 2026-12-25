// N3220 6.3.2.3p3 and 6.5.10p2. The same constraint holds when the integer comes first.
typedef struct Reading { int marker; } Sample;
int inspect(const Sample *p) {
    if (7 != p) return 1;
    return 0;
}
//! error[gcc]@4:11
//! error[clang]@4:11
//! error[ycxx]@4:9

// N3220 6.7.7.3. The element type must be complete.
struct Cell;
int bad(void) {
    struct Cell cells[3] = {};
    return 0;
}
//! error[ycxx]@4:17
//! error[gcc]@4:17
//! error[clang]@4:22

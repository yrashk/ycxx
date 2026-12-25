// N3220 6.7.7.3p1. Check the constant bound before adjustment.
int inspect(int values[0]) {
    return values[0];
}
//! error[gcc]@2:17
//! error[clang]@2:24
//! error[ycxx]@2:24

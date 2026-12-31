// N3096 6.4.2.2 and 6.5.16p2. The predefined array has const elements.
int verify(int i) {
    __func__[0] = 'V';
    return i;
}
//! error[ycxx]@3:13
//! error[gcc]@3:17
//! error[clang]@3:17

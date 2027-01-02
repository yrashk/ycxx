enum { pick = 7 };
int main(void) {
    int pick(void);
    static int n = pick;
    return n;
}
// N3096 6.2.1, 6.5.16.1 and 6.7.10. The block declaration hides the constant.
//! error[ycxx]@4:20
//! error[gcc]@4:20
//! error[gcc]@4:20
//! error[clang]@4:16
//! error[clang]@4:20

// N3096 6.5.2.3 and 6.7.10. The address of a const element cannot initialize a writable pointer.
// FLAGS: -pedantic-errors
struct Packet { int n; double d[]; };
int bad(const struct Packet *p)
{
    double *dp = &p->d[0];
    return 0;
}
//! error[gcc]@6:18
//! error[clang]@6:13
//! error[ycxx]@6:18

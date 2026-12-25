// N3220 6.3.2.3p3 and 6.5.10p2. A nonzero integer literal is not a null pointer constant.
typedef struct Pending Ticket;
int missing(Ticket *p) {
    return p == 1;
}
//! error[gcc]@4:14
//! error[clang]@4:14
//! error[ycxx]@4:17

// N3096 6.5.3.3p1. The call's result must be scalar even with a valid pointer argument.
typedef struct Pending Ticket;
void observe(Ticket *p);
int invalid(Ticket *p) {
    return !observe(p);
}
//! error[ycxx]@5:13
//! error[gcc]@5:12
//! error[clang]@5:12

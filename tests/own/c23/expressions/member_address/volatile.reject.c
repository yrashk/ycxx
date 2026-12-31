// N3096 6.5.3.2p3 and 6.5.16.1. The address retains volatile qualification.
struct Monitor { volatile int value; };
void read_value(const int *);
void bad(struct Monitor *p) {
    read_value(&p->value);
}
// YCXX currently rejects the volatile field before argument conversion.
//! error[ycxx]@5:20
//! error[gcc]@5:16
//! error[clang]@5:16

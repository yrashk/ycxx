// N3220 6.5.17.1 and 6.5.17.3. A mutable structure can contain a const member.
struct Status { const bool live; };
void bad(struct Status *p) {
    p->live += 1;
}
//! error[ycxx]@4:8
//! error[gcc]@4:13
//! error[clang]@4:13

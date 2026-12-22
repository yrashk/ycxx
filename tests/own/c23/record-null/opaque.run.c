// N3096 6.3.2.3p3 and 6.5.9p2-6. The target may remain incomplete in the caller and callee.
typedef struct Pending Ticket;
int missing(const Ticket *p) { return ((nullptr) == (p)); }
int folded(const Ticket *p) { return p == (7 - 7); }
int cast_zero(const Ticket *p) { return (void *)0 == p; }
int main(void) {
    if (missing(0) != 1) return 1;
    if (folded(nullptr) != 1) return 2;
    if (cast_zero(nullptr) != 1) return 3;
    return missing(nullptr) != 1;
}

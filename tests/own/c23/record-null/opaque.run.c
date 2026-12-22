// N3096 6.3.2.3p3 and 6.5.9p2-6. The target may remain incomplete in the caller and callee.
typedef struct Pending Ticket;
int missing(const Ticket *p) { return ((nullptr) == (p)); }
int main(void) {
    if (missing(0) != 1) return 1;
    return missing(nullptr) != 1;
}

// N3096 6.5.3.3p5. Test the type before the return conversion.
typedef struct Pending Ticket;
int check(const Ticket *p) {
    if (!_Generic(!p, int: 1, default: 0)) return 1;
    if (!_Generic(!!((p)), int: 1, default: 0)) return 2;
    return 0;
}
int main(void) { return check(0); }

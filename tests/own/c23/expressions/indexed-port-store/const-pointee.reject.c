// N3096 6.3.2.1p1 and 6.5.16p2. Indirection yields a const int lvalue.
struct Tap { const int *input; };
struct Bank { struct Tap taps[2]; };
extern struct Bank bank;

int write_input(void) {
    *bank.taps[1].input = 29;
    return 0;
}
//! error[ycxx]@7:25
//! error[gcc]@7:25
//! error[clang]@7:25

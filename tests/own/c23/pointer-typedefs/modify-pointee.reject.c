// N3096 6.5.16p2 and 6.7.6.1. The second pointer still refers to const int.
typedef const int *const Fixed, *View;
void check(int *p) {
    View current = p;
    *current = 42; //! error
}

// N3096 §6.5.16.2p1. Pointer subtraction cannot store a difference in p.
void retreat(int *p, int *q) {
    p -= q; //! error@3:7
}

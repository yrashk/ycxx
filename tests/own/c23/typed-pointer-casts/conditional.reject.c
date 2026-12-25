// N3096 6.5.15. The typed null arm cannot stand in for a short pointer.
short *choose(int pick, short *p) {
    return pick ? p : (int *)nullptr; //! error
}

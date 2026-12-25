// N3096 6.5.15 and 6.5.16p2. Two pointer lvalues produce a value.
void reset(int pick, int *p, int *q) {
    (pick ? p : q) = nullptr; //! error
}

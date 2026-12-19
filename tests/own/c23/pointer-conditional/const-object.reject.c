// N3096 6.5.15p7 and 6.5.16p2. The result points to const int.
void change(int pick, const int *p, int *q) {
    *(pick ? p : q) = 42; //! error
}

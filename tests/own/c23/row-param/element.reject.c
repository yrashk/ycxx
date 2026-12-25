// N3096 6.5.16. The array elements are const.
void set(const int (*a)[3]) {
    a[0][2] = 8; //! error
}

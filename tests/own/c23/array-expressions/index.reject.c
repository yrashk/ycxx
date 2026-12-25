// N3096 6.6 and 6.7.10. A runtime value cannot designate an element.
void check(int n) {
    int row[4] = {[n] = n + 1}; //! error:20
}

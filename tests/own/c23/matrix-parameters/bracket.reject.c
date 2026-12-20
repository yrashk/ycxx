// N3096 6.7.6.3. Outer bracket qualification prevents pointer reassignment.
void advance(int a[const 2][3]) {
    a = a + 1; //! error
}

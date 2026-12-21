// N3096 6.7.6.3. The bracket qualifier applies to the adjusted pointer.
void advance(int a[static const 2]) {
    a = a + 1; //! error
}

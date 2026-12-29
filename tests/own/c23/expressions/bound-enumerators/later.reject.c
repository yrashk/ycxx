// N3096 6.2.1p7. The enumerator is declared too late.
void check(void) {
    int slots[Width]; //! error:15
}
enum { Width = 3 };

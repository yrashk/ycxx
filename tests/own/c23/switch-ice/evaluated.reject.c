// N3220 §§6.6p4, 6.8.5.3p3. The chosen arm cannot yield a constant.
void check(int n) {
    switch (n) {
    case 0 ? 7 : 1 / 0: break; //! error
    }
}

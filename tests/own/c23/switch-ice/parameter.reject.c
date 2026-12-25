// N3220 §§6.6p8, 6.8.5.3p3. A cast does not make a parameter constant.
void check(int n, int offset) {
    switch (n) {
    case 3 + (int)offset: break; //! error
    }
}

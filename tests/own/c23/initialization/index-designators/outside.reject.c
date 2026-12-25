// N3220 §6.7.11p3. The computed index equals the bound.
void invalid(void) {
    int data[4] = {[2 + 2] = 7}; //! error@3:21
}

// N3220 §§6.6, 6.7.11p7. Adding a constant does not make an index constant.
void invalid(int n) {
    int data[4] = {[n + 1] = 7}; //! error@3:21
}

// N3220 §6.7.11p3,18. The next positional entry would initialize index 4.
void invalid(void) {
    int data[4] = {[3] = 7, 8}; //! error@3:29
}

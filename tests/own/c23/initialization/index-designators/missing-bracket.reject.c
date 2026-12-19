// N3220 §6.7.11p1. A closing bracket is required after 2.
void invalid(void) {
    int data[4] = {[2 3] = 7}; //! error
}

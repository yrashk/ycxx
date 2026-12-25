// N3220 §6.7.11p1. A designation ends with an equals sign.
void invalid(void) {
    int data[4] = {[2] 7}; //! error@3:24
}

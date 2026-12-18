// N3096 §6.5.16p2. A const element is not a modifiable lvalue.
void invalid(void) {
    static const unsigned int table[2] = {7, 9};
    table[1] = 11; //! error@4:14
}

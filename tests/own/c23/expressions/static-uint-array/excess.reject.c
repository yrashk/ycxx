// N3096 §6.7.10p3. No element corresponds to the third initializer.
unsigned int read_table(void) {
    static const unsigned int table[2] = {7, 9, 11}; //! error@3:49
    return table[0];
}

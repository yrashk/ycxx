// N3096 §6.7.10p5. Static storage requires constant initializers.
unsigned int read_table(unsigned int input) {
    static const unsigned int table[2] = {7, input}; //! error@3:46
    return table[1];
}

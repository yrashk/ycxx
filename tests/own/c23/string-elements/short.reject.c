// N3096 6.7.10. The complete string needs space for every nonterminating byte.
void check(void) {
    char row[2] = {"ab" "c",}; //! error
}

// N3096 6.7. Parentheses cannot introduce a second local with the same name.
void check(void) {
    int value;
    int ((value)); //! error:11
}

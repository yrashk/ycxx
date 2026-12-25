// N3096 6.5.16. The element type retains its const qualifier.
void check(void) {
    static const unsigned char text[] = "ab";
    text[1] = 'z'; //! error
}

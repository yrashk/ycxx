// N3096 6.4.5 and 6.7.10. A wide string cannot initialize signed char elements.
void check(void) {
    static signed char text[] = L"ab"; //! error
}

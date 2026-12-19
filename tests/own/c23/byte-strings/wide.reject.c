// N3096 6.4.5 and 6.7.10. Native wchar_t is incompatible with signed char.
int check(void) {
    signed char row[] = L"ab"; //! error
    return row[0];
}

// N3096 6.5.2.2. A call still requires a compatible argument.
void inspect(const char *bytes);

void check(const int *p) {
    inspect(p); //! error
}

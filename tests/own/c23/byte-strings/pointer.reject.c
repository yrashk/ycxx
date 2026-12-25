// N3096 6.2.5 and 6.5.2.2. The initializer leaves the declared element type intact.
int inspect(char *p);

int check(void) {
    signed char row[] = "xy";
    return inspect(row); //! error
}

// N3096 6.2.1 and 6.5.2.2. A local object hides the function.
int scale(int value);

int check(void) {
    int scale = 3;
    return (scale)(4); //! error
}

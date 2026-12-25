// N3096 6.2.1p7 and 6.5.1p2. The definition below cannot supply a prior declaration.
int read_result(void) {
    return result; //! error
}

int result = 23;

// N3096 6.2.1. Linkage does not extend the identifier's scope.
int read_value(void) {
    {
        extern int value;
    }
    return value; //! error:12
}

int value = 3;

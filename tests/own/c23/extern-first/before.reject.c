// N3096 6.2.1. The name is unavailable before the block declaration.
int read_value(void) {
    int saved = value; //! error:17
    extern int value;
    return saved;
}

int value = 3;

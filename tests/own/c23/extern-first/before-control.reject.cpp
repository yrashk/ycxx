// [basic.scope]. The later definition cannot make the name visible earlier.
int read_value() {
    return value; //! error
}

int value = 3;

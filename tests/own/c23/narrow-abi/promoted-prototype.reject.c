// N3096 6.7p4 and 6.7.6.3p14. Integer promotion does not change a fixed prototype.
int inspect(short);
int inspect(int value) { //! error
    return value;
}

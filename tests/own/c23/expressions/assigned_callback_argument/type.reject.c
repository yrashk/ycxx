// N3096 6.5.2.2p2. An assigned integer variable cannot supply an object pointer.
typedef int (*Visit)(void *);
int bad(Visit cb, int input) {
    int value;
    value = input;
    return cb(value); //! error:15
}

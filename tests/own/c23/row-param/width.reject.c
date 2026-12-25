// N3096 6.5.2.2. The pointed-to row has the wrong width.
int fetch(int (*a)[3]);
int check(void) {
    int data[2][4] = {};
    return fetch(data); //! error
}

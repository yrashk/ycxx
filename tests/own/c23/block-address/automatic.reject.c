// N3096 6.2.1 and 6.6. The local array has automatic storage duration.
int data[2];
void check(void) {
    int data[2] = {};
    static int *p = data; //! error
}

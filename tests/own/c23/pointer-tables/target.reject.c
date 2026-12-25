// N3096 6.5.16. The pointer designates a const object.
static int cell;

void change(void) {
    static const int *slots[] = {&cell};
    *slots[0] = 11; //! error
}

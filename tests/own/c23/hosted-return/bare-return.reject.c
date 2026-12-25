// N3096 6.8.6.4p1. A bare return requires a void result type.
// FLAGS: -pedantic-errors
int main(void) {
    return; //! error
}

// N3096 6.5.9p2. The integer 1 is not a null pointer constant.
// FLAGS: -pedantic-errors
struct Record { int *link; };
struct Record state = {};
int read(void) {
    return state.link == 1; //! error
}

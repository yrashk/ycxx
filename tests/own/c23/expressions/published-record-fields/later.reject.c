// N3096 6.2.1, 6.5.1. A later declaration does not introduce the name here.
struct Record { int count; };
int read(void) {
    return state.count; //! error
}
struct Record state = {};

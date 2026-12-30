// N3096 6.5.2.3p1. The name must belong to the receiver's type.
struct Record { int count; };
struct Other { int total; };
struct Record state = {};
int read(void) {
    return state.total; //! error
}

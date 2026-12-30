// N3096 6.2.1, 6.5.2.3p1. A hidden file-scope declaration cannot supply a missing member.
struct Record { int count; };
struct Local { int total; };
struct Record state = {};
int read(void) {
    struct Local state = {};
    return state.count; //! error
}

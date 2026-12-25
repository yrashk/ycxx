// N3096 6.7.2.1p4 and 6.6. A variable is not an integer constant expression.
extern int bits;
struct State {
    int flags:bits; //! error
};

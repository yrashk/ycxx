// N3096 6.7.2.1p4. The width must be nonnegative.
struct State {
    signed int flags:-1; //! error
};

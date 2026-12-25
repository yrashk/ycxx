// N3096 6.7.2.1p1. The colon requires a constant expression.
struct State {
    unsigned int flags:; //! error
};

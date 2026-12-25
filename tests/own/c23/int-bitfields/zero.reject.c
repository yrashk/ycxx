// N3096 6.7.2.1p4. A zero width requires an unnamed bit-field.
struct State {
    int flags:0; //! error
};

// N3096 6.7.6.2p1. A constant array bound must be positive even for pointer elements.
struct Table {
    int count;
    void *contexts[0]; //! error
};

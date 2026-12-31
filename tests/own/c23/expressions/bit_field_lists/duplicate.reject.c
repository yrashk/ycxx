// N3096 6.2.3 and 6.7.2.1. A pointer and a bit-field share the member name space.
struct Node {
    int link : 7, : 0,
        *link; //! error:10
};

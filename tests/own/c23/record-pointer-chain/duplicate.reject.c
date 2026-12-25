// N3096 6.2.3 and 6.7.2.1. Changing the pointer depth cannot reuse a member name.
struct Chain {
    struct Chain *next;
    struct Chain **next; //! error:20
};

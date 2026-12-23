// [class.mem.general] and [dcl.ptr]. Member names must be distinct.
struct Chain {
    struct Chain *next;
    struct Chain **next; //! error:20
};

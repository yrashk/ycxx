// N3220 6.2.3p1 and 6.7.1p4. Both members occupy the same member name space.
typedef void *Context;
struct State {
    Context user;
    Context user; //! error:13
};

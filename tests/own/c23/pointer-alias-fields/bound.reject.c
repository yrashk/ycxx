// N3220 6.7.3.4p1 and 6.7.7.3p6. Fixed array bounds must agree.
typedef void *Context;
struct Pool { Context items[2]; };
struct Pool { Context items[3]; }; //! error:8

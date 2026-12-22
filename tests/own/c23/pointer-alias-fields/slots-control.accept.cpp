// [dcl.typedef], [dcl.ptr] and [dcl.array]. The member aliases all denote pointers.
typedef const int *Source;
typedef void *Context;
typedef int (*Handler)(int);
struct Slots {
    const Source input;
    Context handles[2];
    Handler run;
    int tail;
};

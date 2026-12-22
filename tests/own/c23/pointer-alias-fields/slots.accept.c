// N3220 6.7.3.2p3, 6.7.7.2p1 and 6.7.9p3. Each alias denotes a complete pointer type.
typedef const int *Source;
typedef void *Context;
typedef int (*Handler)(int);
struct Slots {
    const Source input;
    Context handles[2];
    Handler run;
    int tail;
};

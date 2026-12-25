// N3220 6.7.7.4p6,14 and 6.10.5. Both the adjusted array and the callback are pointers.
#define MARK (3, 1, 3)
typedef int (*Callback)(int);
extern int visit(int values[4], unsigned count, Callback cb)
    __attribute__((__nothrow__, __nonnull__ MARK));
extern int visit(int values[4], unsigned count, Callback cb);

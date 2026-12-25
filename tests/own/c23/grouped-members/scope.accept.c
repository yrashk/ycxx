// N3096 6.2.1 and 6.2.3. Parameter shadowing ends at the prototype boundary.
typedef int Code;
struct Handler {
    int (*Code)(int Code);
    int (*next)(Code);
    Code state;
};

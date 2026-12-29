// N3096 6.7.2.3p4-5 and 6.7.6.3p11,14. Completion preserves the parameter type.
typedef struct Entry Item;
typedef int (*Visitor)(void *context, const Item value);
typedef int Visit(void *, struct Entry);
struct Entry { int key; };
typedef int (*Visitor)(void *, struct Entry);
typedef int Visit(void *context, volatile Item value);

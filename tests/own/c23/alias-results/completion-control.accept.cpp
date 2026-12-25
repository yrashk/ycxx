// [dcl.typedef] and [dcl.fct]. Completion preserves the result type.
typedef struct Entry Item;
typedef struct Entry *Handle;
struct Entry *lookup(int);
extern Item *lookup(int key);
struct Entry { int value; };
Handle lookup(int);
Item *lookup(int);

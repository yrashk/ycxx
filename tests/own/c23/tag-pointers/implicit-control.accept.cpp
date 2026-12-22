// [dcl.type.elab] and [dcl.typedef]. Completing Cell preserves the pointer type.
typedef struct Cell *Link;
struct Cell { int value; };
typedef struct Cell *Link;

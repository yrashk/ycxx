// N3220 6.2.1p7 and 6.2.3p1. The ordinary alias and the tag can name different types.
typedef int Code;
typedef struct Code Entry;
typedef Entry *Ref;
typedef struct Code *Ref;

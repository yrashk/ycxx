// N3220 6.7.3.4p4-5, 6.7.7.4p14 and 6.7.9p3. Completion preserves the result type.
typedef struct Entry Item;
typedef struct Entry *Handle;
struct Entry *lookup(int);
extern Item *lookup(int key);
struct Entry { int value; };
Handle lookup(int);
Item *lookup(int);

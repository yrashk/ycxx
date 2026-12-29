// N3096 6.7.6.3p14 and 6.7.8p3. Top-level qualification does not change compatibility.
typedef struct Entry { int key; } Item;
typedef int (*Inspect)(const struct Entry value);
typedef int (*Visitor)(Item);
extern int install(Inspect visit);
extern int install(Visitor);
